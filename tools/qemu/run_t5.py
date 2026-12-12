#!/usr/bin/env python3
"""Build and run T5 QEMU with UART0 console and UART1 browser panel."""
import argparse
from pathlib import Path
import os
import signal
import subprocess
import time
import threading
from viewer import default_viewer, launch, close
from screen_bridge import Bridge, serve
from uart_mux import Mux

ROOT=Path(__file__).resolve().parents[2]
DEFAULT_QEMU = os.environ.get('MM_QEMU_BIN', str(ROOT/'upstream/qemu/qemu/bin/qemu-system-xtensa'))  # override: MM_QEMU_BIN


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--qemu',default=DEFAULT_QEMU)
    ap.add_argument('--viewer', choices=('native','browser'), default=default_viewer())
    ap.add_argument('--no-build',action='store_true')
    ap.add_argument('--port',type=int,default=8765)
    ap.add_argument('--uart-port',type=int,default=5556)
    ap.add_argument('--console-port',type=int,default=5555)
    a=ap.parse_args()
    pio=ROOT/'.venv/bin/pio'
    if not pio.exists(): pio=Path.home()/'.platformio/penv/bin/pio'
    if not a.no_build: subprocess.run([str(pio),'run','-e','t5_qemu'],cwd=ROOT,check=True)
    image=ROOT/'artifacts/t5-qemu-screen.bin';image.parent.mkdir(exist_ok=True)
    # Create securely before esptool opens it; never merge a physical board dump.
    fd=os.open(image,os.O_CREAT|os.O_TRUNC|os.O_WRONLY,0o600);os.close(fd);image.chmod(0o600)
    pkg=Path.home()/'.platformio/packages';build=ROOT/'.pio/build/t5_qemu'
    subprocess.run([str(pio.parent/'python'),str(pkg/'tool-esptoolpy/esptool.py'),'--chip','esp32s3','merge_bin','-o',str(image),
        '--flash_mode','dio','--flash_freq','80m','--flash_size','16MB','--fill-flash-size','16MB',
        '0x0',str(build/'bootloader.bin'),'0x8000',str(build/'partitions.bin'),
        '0xe000',str(pkg/'framework-arduinoespressif32/tools/partitions/boot_app0.bin'),'0x10000',str(build/'firmware.bin')],check=True)
    q=subprocess.Popen([a.qemu,'-accel','tcg,thread=single','-nographic','-monitor','none','-machine','esp32s3','-m','8M',
        '-global','driver=ssi_psram,property=is_octal,value=true','-drive',f'file={image},if=mtd,format=raw',
        '-serial',f'tcp:127.0.0.1:{a.console_port},server=on,wait=off',
        '-serial',f'tcp:127.0.0.1:{a.uart_port},server=on,wait=on'])
    b=srv=mux=window=None
    def stop(*_): raise KeyboardInterrupt
    signal.signal(signal.SIGTERM,stop)
    try:
        mux=Mux(a.uart_port,a.uart_port+1,a.uart_port+2)
        for _ in range(100):
            if q.poll() is not None: raise RuntimeError('QEMU exited')
            try: b=Bridge('127.0.0.1',a.uart_port+1);break
            except ConnectionRefusedError: time.sleep(.1)
        if b is None: raise RuntimeError('UART1 did not open')
        srv=serve(b,a.port)
        print(f'T5 QEMU: http://127.0.0.1:{a.port}/ · console TCP {a.console_port}',flush=True)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        if a.viewer == 'native': window=launch(a.port, 'T5')
        while q.poll() is None and (window is None or window.poll() is None): time.sleep(.2)
    except KeyboardInterrupt: pass
    finally:
        close(window)
        if srv: srv.shutdown(); srv.server_close()
        if b: b.close()
        if mux: mux.close()
        q.terminate()
        try: q.wait(5)
        except subprocess.TimeoutExpired: q.kill();q.wait()

if __name__=='__main__': main()
