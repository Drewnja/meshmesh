#!/usr/bin/env python3
"""Local-only QEMU UART1 screen bridge. Standard library only."""
import argparse
import importlib.util
import json
from pathlib import Path
import socket
import struct
import threading
import time
import zlib
from http.server import ThreadingHTTPServer

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('t5live', ROOT / 'tools/ui_preview/live.py')
live = importlib.util.module_from_spec(spec)
spec.loader.exec_module(live)


def png(px, w=960, h=540):
    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t+d) & 0xffffffff)
    raw = b''.join(b'\0'+px[y*w:(y+1)*w] for y in range(h))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR', struct.pack('>IIBBBBB', w,h,8,0,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b'')


class Bridge:
    def __init__(self, host, port):
        self.host, self.port, self.closed = host, port, False
        self.sock = socket.create_connection((host, port), timeout=10)
        self.sock.settimeout(None)
        self.lock = threading.Lock()
        self.frames = {}
        self.last = {}
        self.seq = self.count = self.depth = 0
        self.updated = self.started = time.time()
        self.bytes = 0
        self.transfer_ms = 0
        self.error = None
        threading.Thread(target=self.receive, daemon=True).start()

    def read(self, n):
        out = bytearray()
        while len(out)<n:
            b=self.sock.recv(n-len(out))
            if not b: raise EOFError('UART1 closed')
            out.extend(b)
        return bytes(out)

    def receive(self):
        while not self.closed:
            try:
                while not self.closed:
                    magic=self.read(4)
                    if magic==b'MMSJ':
                        n=struct.unpack('<I',self.read(4))[0]
                        if n>16384: raise ValueError('oversized state')
                        self.last=json.loads(self.read(n))
                        continue
                    if magic!=b'MMSF': raise ValueError('invalid frame sync')
                    frame_start=time.perf_counter()
                    seq,w,h,depth,n=struct.unpack('<IHHBI',self.read(13))
                    if (w,h)!=(960,540) or depth not in (1,4,8) or n>960*540*3 or n%3:
                        raise ValueError('invalid frame header')
                    payload=self.read(n)
                    transfer_ms=(time.perf_counter()-frame_start)*1000
                    pixels=bytearray()
                    for i in range(0,n,3):
                        run=payload[i]|payload[i+1]<<8
                        if not run or len(pixels)+run>w*h: raise ValueError('invalid RLE')
                        pixels.extend(bytes([payload[i+2]])*run)
                    if len(pixels)!=w*h: raise ValueError('short frame')
                    image=png(pixels)
                    with self.lock:
                        self.frames['raw' if depth==8 else 'panel']=image
                        self.bytes+=n+17;self.transfer_ms=transfer_ms
                        if depth!=8:
                            self.seq=seq;self.count+=1;self.depth=depth;self.updated=time.time()
            except (OSError, EOFError, ValueError) as e:
                self.error=str(e)
                try: self.sock.close()
                except OSError: pass
                while not self.closed:
                    time.sleep(.5)
                    try:
                        sock=socket.create_connection((self.host,self.port),timeout=2)
                        sock.settimeout(None)
                        with self.lock:
                            self.sock=sock
                            self.error=None
                            self.frames={}; self.last={}; self.seq=self.count=0
                            self.started=time.time()
                        break
                    except OSError: pass

    def cmd(self, line):
        # Same browser controls and insertion path as ui_preview/live.py.
        keys={'BOOT':0x86,'BACK':0x86,'BOOTHOLD':0x82,'HOME':0x82,'SIDE':0x88,'SIDEHOLD':0xa3,
              'OK':13,'DEL':8,'UP':0xb5,'DOWN':0xb6,'LEFT':0xb4,'RIGHT':0xb7,'MSG':0x81}
        arg=line.split(' ',1)
        op=arg[0];value=arg[1] if len(arg)>1 else ''
        if '\n' in line or '\r' in line or len(line.encode())>1000: return {'ok':False,'error':'invalid input'}
        if op in ('tap','hold'):
            try: x,y=map(int,value.split())
            except ValueError: return {'ok':False,'error':'coordinates required'}
            if not (0<=x<960 and 0<=y<540): return {'ok':False,'error':'outside panel'}
            wire=f'touch {"t" if op=="tap" else "h"} {x} {y}'
        elif op=='swipe' and value in ('u','d','l','r'): wire=f'touch {value} 480 270'
        elif op=='key' and value in keys: wire=f'key {keys[value]}'
        elif op=='text': wire=line
        elif op in ('status','frame'): wire='state'
        else: return {'ok':False,'error':'unsupported QEMU command'}
        try:
            with self.lock: self.sock.sendall((wire+'\n').encode())
        except OSError as e: return {'ok':False,'error':str(e)}
        return {'ok':True}

    def state(self):
        self.cmd('status')
        with self.lock:
            now=time.time()
            return dict(ok=not self.error,error=self.error,page=self.last.get('page'),ui=self.last,
                        seq=self.seq,refreshes=self.count,depth=self.depth,lang='en',rotated=False,
                        updated=self.updated,server_time=now,ms=(now-self.started)*1000,
                        fps=self.count/max(.001,now-self.started),bytes=self.bytes,transfer_ms=self.transfer_ms)

    def image(self, mode):
        with self.lock: return self.frames.get(mode,png(bytes([255])*(960*540)))

    def close(self):
        self.closed=True
        try: self.sock.shutdown(socket.SHUT_RDWR)
        except OSError: pass
        self.sock.close()


def serve(bridge, port):
    # Share the actual simulator page and HTTP handler rather than copying its pointer/keyboard logic.
    live.PAGE=live.PAGE.replace('<title>T5 simulator</title>','<title>T5 QEMU</title>').replace('<button id="rot">','<button hidden id="rot">').replace('<label>Lang <select','<label hidden>Lang <select')
    live.PAGE=live.PAGE.replace(' · sim ${(s.ms/1000).toFixed(0)}s', ' · QEMU ${(s.fps||0).toFixed(2)} fps · UART ${s.bytes||0} B · wire ${(s.transfer_ms||0).toFixed(1)} ms · age ${Math.round((s.server_time-s.updated)*1000)} ms')
    return ThreadingHTTPServer(('127.0.0.1',port),live.make_handler(bridge))


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--uart-port',type=int,default=5556)
    ap.add_argument('--port',type=int,default=8765)
    a=ap.parse_args();b=Bridge('127.0.0.1',a.uart_port);srv=serve(b,a.port)
    print(f'http://127.0.0.1:{a.port}/',flush=True)
    try: srv.serve_forever()
    except KeyboardInterrupt: pass
    finally: srv.server_close();b.close()

if __name__=='__main__': main()
