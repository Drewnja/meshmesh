#!/usr/bin/env python3
"""Launch isolated QEMU MeshMesh nodes and their multiplexed UART1 hub (stdlib only)."""
import argparse
import fcntl
import os
import signal
import subprocess
import sys
import time
from viewer import default_viewer, launch, close
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_QEMU = os.environ.get('MM_QEMU_BIN', str(ROOT/'upstream/qemu/qemu/bin/qemu-system-xtensa'))  # override: MM_QEMU_BIN

class Mesh:
    def __init__(self, count=3, base=19000, qemu=DEFAULT_QEMU, topology=None, fresh=False, build=False, loss=0, latency=0, seed=1, screens=False, http_base=8765, viewer=None):
        self.windows = []; self.bridges = []; self.servers = []; self.muxes = []; self.processes = []; self.files = []; self.lock = None; self.base = base; self.count = count
        try:
            image = ROOT / '.pio/build/t5_qemu'
            if build or not (image/'firmware.bin').exists():
                pio = ROOT/'.venv/bin/pio'
                subprocess.run([str(pio if pio.exists() else Path.home()/'.platformio/penv/bin/pio'), 'run', '-e', 't5_qemu'], cwd=ROOT, check=True)
            directory = ROOT/'artifacts/qemu'; directory.mkdir(parents=True, exist_ok=True)
            self.lock = (directory/'.mesh.lock').open('a')
            fcntl.flock(self.lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            logs = ROOT/'logs'; logs.mkdir(exist_ok=True)
            for i in range(count):
                name = chr(65+i); flash = directory/f'{name}.bin'
                if fresh or not flash.exists():
                    # No physical dump: start with erased flash and the four build components.
                    fd = os.open(flash, os.O_CREAT | os.O_TRUNC | os.O_WRONLY, 0o600)
                    with os.fdopen(fd, 'wb') as f:
                        f.write(b'\xff'*(16*1024*1024))
                        for offset, path in [(0,image/'bootloader.bin'),(0x8000,image/'partitions.bin'),(0xe000,Path.home()/'.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin'),(0x10000,image/'firmware.bin')]:
                            f.seek(offset); f.write(path.read_bytes())
                flash.chmod(0o600)
                log = logs/f'qemu-{name}.log'; log.touch(mode=0o600); log.chmod(0o600)
                output = log.open('wb'); self.files.append(output)
                cmd = [qemu,'-accel','tcg,thread=single','-nographic','-monitor','none','-machine','esp32s3','-m','8M','-global','driver=ssi_psram,property=is_octal,value=true','-drive',f'file={flash},if=mtd,format=raw']
                # UART0 console; UART1 multiplexes screen and packet radio.
                for port in (base+i,base+300+i): cmd += ['-serial',f'tcp:127.0.0.1:{port},server=on,wait=off']
                self.processes.append(subprocess.Popen(cmd, stdout=output, stderr=subprocess.STDOUT, cwd=ROOT))
            from uart_mux import Mux
            from screen_bridge import Bridge, serve
            import threading
            for i in range(count):
                self.muxes.append(Mux(base+300+i, base+200+i, base+100+i))
                if screens:
                    bridge = Bridge('127.0.0.1', base+200+i); self.bridges.append(bridge)
                    server = serve(bridge, http_base+i); self.servers.append(server)
                    threading.Thread(target=server.serve_forever, daemon=True).start()
                    if (viewer or default_viewer()) == 'native': self.windows.append(launch(http_base+i, f'T5 {chr(65+i)}'))
                    print(f'{chr(65+i)} screen: http://127.0.0.1:{http_base+i}/', flush=True)
            cmd = [sys.executable,str(ROOT/'tools/qemu/radio_hub.py'),'--loss',str(loss),'--latency',str(latency),'--seed',str(seed)]
            for i in range(count): cmd += ['--node',f'{chr(65+i)}:{base+100+i}']
            if topology: cmd += ['--topology',str(topology)]
            self.processes.append(subprocess.Popen(cmd, cwd=ROOT))
        except BaseException:
            self.close(); raise

    def close(self):
        for window in self.windows: close(window)
        for s in self.servers: s.shutdown(); s.server_close()
        for b in self.bridges: b.close()
        for m in self.muxes: m.close()
        for p in self.processes:
            if p.poll() is None: p.terminate()
        for p in self.processes:
            try: p.wait(timeout=5)
            except subprocess.TimeoutExpired: p.kill(); p.wait()
        for f in self.files: f.close()
        if self.lock: self.lock.close()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('-n',type=int,default=3); p.add_argument('--base-port',type=int,default=19000)
    p.add_argument('--qemu',default=os.environ.get('QEMU',DEFAULT_QEMU)); p.add_argument('--topology',type=Path)
    p.add_argument('--fresh',action='store_true'); p.add_argument('--build',action='store_true')
    p.add_argument('--loss',type=float,default=0); p.add_argument('--latency',type=float,default=0); p.add_argument('--seed',type=int,default=1)
    p.add_argument('--viewer', choices=('native','browser'), default=default_viewer())
    p.add_argument('--screens',action='store_true'); p.add_argument('--http-base',type=int,default=8765)
    a = p.parse_args()
    if not 1 <= a.n <= 26: p.error('n must be 1..26')
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    mesh = Mesh(a.n,a.base_port,a.qemu,a.topology,a.fresh,a.build,a.loss,a.latency,a.seed,a.screens,a.http_base,a.viewer)
    try:
        print(f'UART0 consoles: 127.0.0.1:{a.base_port}..{a.base_port+a.n-1}',flush=True)
        while all(p.poll() is None for p in mesh.processes): time.sleep(.5)
    except KeyboardInterrupt: pass
    finally: mesh.close()

if __name__ == '__main__': main()
