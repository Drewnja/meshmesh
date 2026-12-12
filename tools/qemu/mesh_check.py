#!/usr/bin/env python3
"""Exercise real MeshCore adverts, DM/ACK and channel packets over three UART1 radios."""
import argparse
import json
import signal
import sys
import socket
import time
from pathlib import Path
from run_mesh import Mesh, ROOT, DEFAULT_QEMU

class Console:
    def __init__(self, port):
        deadline = time.monotonic()+120
        while True:
            try: self.sock = socket.create_connection(('127.0.0.1',port),timeout=1); break
            except OSError:
                if time.monotonic()>deadline: raise
                time.sleep(.2)
        self.sock.settimeout(.5); self.buffer=bytearray()

    def ready(self):
        deadline=time.monotonic()+120
        while time.monotonic()<deadline:
            try:
                data=self.sock.recv(16384)
                if not data: raise RuntimeError('console closed during boot')
                self.buffer.extend(data)
            except socket.timeout: continue
            if b'READY:' in self.buffer:
                self.buffer.clear(); return
        raise TimeoutError('boot READY')

    def command(self, command, timeout=30):
        self.sock.sendall((command+'\n').encode()); deadline=time.monotonic()+timeout
        while time.monotonic()<deadline:
            try:
                data=self.sock.recv(16384)
                if not data: raise RuntimeError('console closed')
                self.buffer.extend(data)
            except socket.timeout: continue
            while b'\n' in self.buffer:
                raw, _, tail=self.buffer.partition(b'\n'); self.buffer=bytearray(tail)
                line=raw.decode('utf-8','replace').strip()
                if line.startswith('ERR radio busy'): return None
                if line.startswith('ERR'): raise RuntimeError(line)
                if line.startswith('OK'): return line
                if line.startswith(('{','[')):
                    try: return json.loads(line)
                    except json.JSONDecodeError: pass
        raise TimeoutError(command.split()[0])


def until(fn, timeout=180):
    deadline=time.monotonic()+timeout
    while time.monotonic()<deadline:
        try: value=fn()
        except TimeoutError: value=None
        if value: return value
        time.sleep(.3)
    raise AssertionError('condition timed out')


def main():
    p=argparse.ArgumentParser(description=__doc__); p.add_argument('--qemu',default=DEFAULT_QEMU); p.add_argument('--base-port',type=int,default=19000)
    a=p.parse_args(); topology=ROOT/'artifacts/qemu/line.json'; topology.parent.mkdir(parents=True,exist_ok=True)
    topology.write_text(json.dumps({'A':{'B':{}},'B':{'A':{},'C':{}},'C':{'B':{}}}))
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    mesh=Mesh(3,a.base_port,a.qemu,topology,fresh=True); nodes=[]
    try:
        nodes=[Console(a.base_port+i) for i in range(3)]
        for n in nodes: n.ready()
        initial=[n.command('status') for n in nodes]
        for i,n in enumerate(nodes):
            assert initial[i]['radio'] and initial[i]['radio_virtual']
            n.command('clock '+json.dumps({'unix':int(time.time())}))
            until(lambda: n.command('set '+json.dumps({'name':chr(65+i),'relay':i==1,'net_auto':False})))
        for n in nodes: n.command('hello')
        until(lambda: all(len(n.command('nodes'))==2 for n in nodes))
        print('PASS adverts: contacts learned through A-B-C',flush=True)
        def message(source,dest,text,receivers,ack=False):
            source.command('send '+dest+' '+text)
            def received():
                histories=[n.command('messages') for n in nodes]
                for i in receivers:
                    copies=[m for m in histories[i] if m.get('text')==text and not m.get('outgoing')]
                    assert len(copies)<=1, 'duplicate history message'
                    if len(copies)!=1: return False
                if ack:
                    sent=[m for m in histories[0] if m.get('text')==text and m.get('outgoing')]
                    if not sent or sent[0].get('status')!=3: return False
                    if text=='qemu-relayed-ack': assert sent[0].get('hops',0)>=1, 'missing relay path'
                return True
            until(received)
            print('PASS '+text,flush=True)
        message(nodes[0],initial[1]['node'],'qemu-direct-ack',[1],True)
        message(nodes[0],initial[2]['node'],'qemu-relayed-ack',[2],True)
        message(nodes[0],'ALL','qemu-channel',[1,2])
        # Allow late retries/duplicates to arrive before the final unique-history assertion.
        time.sleep(3)
        for i,n in enumerate(nodes):
            s=n.command('status'); assert s['boot']==initial[i]['boot']; assert s['rx']>initial[i]['rx'] and s['tx']>initial[i]['tx']; assert s['diagnostic_rx']==0
            history=n.command('messages')
            for text in ('qemu-direct-ack','qemu-relayed-ack','qemu-channel'):
                assert sum(m.get('text')==text for m in history)<=1
        assert nodes[1].command('status')['relayed']>0
        print('PASS unique messages, boot counters, RX/TX, relay; no diagnostic injection',flush=True)
    finally:
        for n in nodes: n.sock.close()
        mesh.close()

if __name__=='__main__': main()
