#!/usr/bin/env python3
"""Split the QEMU UART1 screen and CRC-protected packet streams (stdlib only)."""
import argparse
import binascii
import socket
import threading
import time

class Mux:
    def __init__(self, uart, screen, radio):
        self.closed = False
        self.uart_port = uart
        self.clients = {}; self.listeners = []; self.lock = threading.Lock()
        self.uart = None
        for _ in range(100):
            try:
                self.uart = socket.create_connection(('127.0.0.1', uart), 1); break
            except OSError: time.sleep(.1)
        if self.uart is None: raise RuntimeError('UART1 did not open')
        self.uart.settimeout(None)
        for kind, port in [('screen', screen), ('radio', radio)]:
            listener = socket.socket(); listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            listener.bind(('127.0.0.1', port)); listener.listen(); self.listeners.append(listener)
            threading.Thread(target=self.accept, args=(kind, listener), daemon=True).start()
        threading.Thread(target=self.receive, daemon=True).start()

    def accept(self, kind, listener):
        while not self.closed:
            try: client, _ = listener.accept()
            except OSError: return
            self.clients[kind] = client
            pending = b''
            try:
                while data := client.recv(4096):
                    # Radio clients send complete frames; screen commands end in newline.
                    # Buffer below so concurrent host writers cannot interleave packets.
                    pending += data
                    while pending:
                        if kind == 'radio':
                            if len(pending) < 5: break
                            size = int.from_bytes(pending[3:5], 'little') + 7
                        else:
                            end = pending.find(b'\n')
                            if end < 0: break
                            size = end + 1
                        if len(pending) < size: break
                        with self.lock: self.uart.sendall(pending[:size])
                        pending = pending[size:]
            except OSError: pass
            finally:
                self.clients.pop(kind, None); client.close()

    def receive(self):
        while not self.closed:
            self.receive_stream()
            if self.closed: return
            try: self.uart.close()
            except OSError: pass
            while not self.closed:
                time.sleep(.5)
                try:
                    uart = socket.create_connection(('127.0.0.1', self.uart_port), 1)
                    uart.settimeout(None)
                    with self.lock:
                        if self.closed:
                            uart.close(); return
                        self.uart = uart
                    break
                except OSError: pass

    def receive_stream(self):
        pending = bytearray()
        try:
            while data := self.uart.recv(65536):
                pending.extend(data)
                while len(pending) >= 5:
                    if pending[:2] == b'MR':
                        size = int.from_bytes(pending[3:5], 'little') + 7; kind = 'radio'
                        if size > 266: del pending[0]; continue
                    elif pending[:4] in (b'MMSF', b'MMSJ'):
                        header = 17 if pending[:4] == b'MMSF' else 8
                        if len(pending) < header: break
                        size = header + int.from_bytes(pending[header-4:header], 'little'); kind = 'screen'
                        if size > 2000000: del pending[0]; continue
                    else: del pending[0]; continue
                    if len(pending) < size: break
                    packet = bytes(pending[:size]); del pending[:size]
                    if kind == 'radio' and binascii.crc_hqx(packet[2:-2], 0xffff) != int.from_bytes(packet[-2:], 'little'): continue
                    client = self.clients.get(kind)
                    if client:
                        try: client.sendall(packet)
                        except OSError: pass
        except OSError: pass

    def close(self):
        self.closed = True
        for s in [self.uart, *self.listeners, *list(self.clients.values())]:
            try: s.shutdown(socket.SHUT_RDWR)
            except OSError: pass
            s.close()

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--uart', type=int, required=True); p.add_argument('--screen', type=int, required=True); p.add_argument('--radio', type=int, required=True)
    a = p.parse_args(); mux = Mux(a.uart, a.screen, a.radio)
    try:
        while True: time.sleep(1)
    except KeyboardInterrupt: pass
    finally: mux.close()

if __name__ == '__main__': main()
