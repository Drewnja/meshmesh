#!/usr/bin/env python3
"""Headless smoke against run_t5.py. Writes only ignored local PNGs."""
import argparse
import json
from pathlib import Path
import socket
import struct
import time
import urllib.request


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--port',type=int,default=8765)
    ap.add_argument('--console-port',type=int,default=5555)
    a=ap.parse_args();url=f'http://127.0.0.1:{a.port}'
    def get(path): return urllib.request.urlopen(url+path,timeout=5).read()
    def state(): return json.loads(get('/api/state'))
    def cmd(s):
        r=json.loads(urllib.request.urlopen(urllib.request.Request(url+'/api/cmd',data=s.encode()),timeout=5).read())
        assert r['ok'],r
    def until(test,timeout=60):
        end=time.monotonic()+timeout
        while time.monotonic()<end:
            s=state()
            if test(s): return s
            time.sleep(.2)
        raise AssertionError(state())
    def shot(name):
        b=get('/frame.png');assert struct.unpack('>II',b[16:24])==(960,540)
        out=Path(__file__).resolve().parents[2]/'logs';out.mkdir(exist_ok=True)
        (out/name).write_bytes(b);return b
    initial=until(lambda s:s['refreshes']>0 and s.get('page'))
    if initial['page']=='role':
        cmd('key OK')
        until(lambda s:s['page']!='role')
    cmd('key BOOTHOLD')
    until(lambda s:s['page']=='home')
    before=shot('qemu-screen-home.png')
    start=time.monotonic();cmd('tap 720 135') # production MSG strip, x=640..799, y=90..179
    s=until(lambda s:s['page']=='threads')
    tap_seconds=time.monotonic()-start
    until(lambda s:s['seq']>initial['seq'])
    until(lambda s:get('/frame.png')!=before)
    after=shot('qemu-screen-threads.png');assert before!=after
    cmd('key OK')
    chat=until(lambda s:s['page']=='chat')
    time.sleep(.5)
    chat=state()
    for _ in chat.get('ui',{}).get('composer',''):
        cmd('key DEL')
    until(lambda s:not s.get('ui',{}).get('composer'))
    cmd('text QEMU smoke')
    until(lambda s:s.get('ui',{}).get('composer')=='QEMU smoke')
    cmd('key BOOT')
    until(lambda s:s['page']=='threads')
    cmd('key BOOT')
    until(lambda s:s['page']=='home')
    # UART0 checks real firmware commands independently of bridge metadata.
    with socket.create_connection(('127.0.0.1',a.console_port),timeout=5) as console:
        console.sendall(b'status\nui\n');console.settimeout(5)
        data=b'';end=time.monotonic()+15
        while time.monotonic()<end:
            data+=console.recv(65536)
            if b'"page":"home"' in data and b'"touch":true' in data: break
        assert b'"touch":true' in data and b'"page":"home"' in data
    print(json.dumps(dict(ok=True,tap_seconds=round(tap_seconds,3),total_seconds=round(time.monotonic()-start,3),frames=s['refreshes'],png_size=[960,540])))

if __name__=='__main__': main()
