#!/usr/bin/env python3
"""Seeded UART packet hub. Wire: MR, type:u8, length:u16le, body, CRC16-CCITT:u16le."""
import argparse
import binascii
import heapq
import json
import random
import selectors
import socket
import struct
import time
from pathlib import Path


def frame(kind, body):
    data = struct.pack('<BH', kind, len(body)) + body
    return b'MR' + data + struct.pack('<H', binascii.crc_hqx(data, 0xffff))


def frames(buffer):
    while len(buffer) >= 5:
        if buffer[:2] != b'MR':
            del buffer[0]
            continue
        size = int.from_bytes(buffer[3:5], 'little')
        if size > 259:
            del buffer[0]
            continue
        if len(buffer) < size + 7:
            return
        raw = bytes(buffer[:size+7]); del buffer[:size+7]
        if binascii.crc_hqx(raw[2:-2], 0xffff) == int.from_bytes(raw[-2:], 'little'):
            yield raw[2], raw[5:-2]


class Hub:
    def __init__(self, ports, topology=None, loss=0, latency=0, seed=1, log='logs/qemu-radio.jsonl'):
        self.ports, self.topology = ports, topology
        self.loss, self.latency, self.rng = loss, latency / 1000, random.Random(seed)
        self.selector = selectors.DefaultSelector(); self.nodes = {}; self.pending = []; self.serial = 0
        path = Path(log); path.parent.mkdir(parents=True, exist_ok=True)
        path.touch(mode=0o600); path.chmod(0o600); self.log = path.open('w')

    def connect(self):
        for name, port in self.ports.items():
            if name in self.nodes: continue
            try: sock = socket.create_connection(('127.0.0.1', port), timeout=.1)
            except OSError: continue
            sock.setblocking(False)
            self.nodes[name] = dict(sock=sock, buffer=bytearray(), profile=None, output=bytearray())
            self.selector.register(sock, selectors.EVENT_READ, name)

    def step(self):
        self.connect()
        for key, _ in self.selector.select(.01):
            name = key.data; node = self.nodes[name]
            try: data = node['sock'].recv(4096)
            except BlockingIOError: continue
            if not data:
                self.selector.unregister(node['sock']); node['sock'].close(); del self.nodes[name]; continue
            node['buffer'].extend(data)
            for kind, body in frames(node['buffer']):
                if kind == 1 and len(body) == 16: node['profile'] = body
                if kind != 2 or not 2 <= len(body) <= 255: continue
                self.log.write(json.dumps(dict(time=time.time(), source=name, hex=body.hex(), type=(body[0] >> 2) & 15))+'\n'); self.log.flush()
                for dest, other in self.nodes.items():
                    if dest == name or node['profile'] is None or node['profile'] != other['profile']: continue
                    link = {} if self.topology is None else self.topology.get(name, {}).get(dest)
                    if link is None or self.rng.random()*100 < self.loss: continue
                    packet = frame(3, struct.pack('<hh', round(link.get('rssi', -85)*4), round(link.get('snr', 9)*4))+body)
                    self.serial += 1
                    heapq.heappush(self.pending, (time.monotonic()+self.latency, self.serial, dest, packet))
        while self.pending and self.pending[0][0] <= time.monotonic():
            _, _, dest, packet = heapq.heappop(self.pending)
            if dest in self.nodes: self.nodes[dest]['output'].extend(packet)
        for node in self.nodes.values():
            if node['output']:
                try: n = node['sock'].send(node['output']); del node['output'][:n]
                except BlockingIOError: pass

    def close(self):
        for node in self.nodes.values(): node['sock'].close()
        self.selector.close(); self.log.close()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--node', action='append', required=True, help='A:9001')
    p.add_argument('--topology', type=Path); p.add_argument('--loss', type=float, default=0)
    p.add_argument('--latency', type=float, default=0, help='milliseconds'); p.add_argument('--seed', type=int, default=1)
    a = p.parse_args()
    if not 0 <= a.loss <= 100: p.error('loss must be 0..100')
    hub = Hub(dict((n, int(port)) for n, port in (v.split(':') for v in a.node)), json.loads(a.topology.read_text()) if a.topology else None, a.loss, a.latency, a.seed)
    try:
        while True: hub.step()
    except KeyboardInterrupt: pass
    finally: hub.close()

if __name__ == '__main__': main()
