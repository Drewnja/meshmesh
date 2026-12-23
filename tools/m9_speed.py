#!/usr/bin/env python3
"""PC side of the M9 Wi-Fi speed test: serves random test data to the local network, nothing else.

  python3 tools/m9_speed.py                 listen on this computer's local address, port 8765, for 30 minutes
  python3 tools/m9_speed.py --bind 192.168.1.5 --port 9000 --minutes 5
  python3 tools/m9_speed.py --selftest      check the server on 127.0.0.1

On the M9: Settings > Advanced settings > Wi-Fi speed test, choose "PC on this network", E, type the address
printed here, OK. The only request answered is GET /speed?bytes=N. No file is opened, nothing is stored and
only private or loopback addresses are served. The connection is plain HTTP and the data is random.
"""
import argparse, ipaddress, os, re, socket, sys, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT, LIMIT, CLIENTS = 8765, 64 * 1024 * 1024, 8
BLOCK = os.urandom(64 * 1024)  # random, so that nothing on the way can compress it
REQUEST = re.compile(r'/speed\?bytes=(\d{1,9})')


def local_only(address):
    ip = ipaddress.ip_address(address)
    return ip.version == 4 and (ip.is_loopback or ip.is_link_local or any(
        ip in ipaddress.ip_network(n) for n in ('10.0.0.0/8', '172.16.0.0/12', '192.168.0.0/16')))


def local_address():
    """The address of the interface that leads to the network. Connecting a UDP socket sends no packet."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        try:
            s.connect(('192.0.2.1', 9))
            return s.getsockname()[0]
        except OSError:
            return ''


class Handler(BaseHTTPRequestHandler):
    server_version, sys_version, timeout = 'M9Speed', '', 10

    def refuse(self, code):
        self.send_response(code)
        self.send_header('Content-Length', '0')
        self.send_header('Connection', 'close')
        self.end_headers()

    def do_GET(self):
        self.close_connection = True
        wanted = REQUEST.fullmatch(self.path)
        if not wanted:
            return self.refuse(404)
        size = int(wanted[1])
        if not 0 < size <= LIMIT:
            return self.refuse(400)
        if not self.server.slots.acquire(blocking=False):
            return self.refuse(503)
        sent, began = 0, time.monotonic()
        try:
            self.send_response(200)
            self.send_header('Content-Type', 'application/octet-stream')
            self.send_header('Content-Length', str(size))
            self.send_header('Cache-Control', 'no-store')
            self.send_header('Connection', 'close')
            self.end_headers()
            while sent < size:
                n = min(len(BLOCK), size - sent)
                self.wfile.write(memoryview(BLOCK)[:n])
                sent += n
        except OSError:
            pass  # the M9 closes the connection when its 10 seconds are over
        finally:
            self.server.slots.release()
        if not self.server.quiet:
            print(f'{self.client_address[0]}  {sent / 1e6:.1f} MB queued in {time.monotonic() - began:.1f} s')

    def log_message(self, *_):
        pass


class Server(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, address, quiet=False):
        self.slots, self.quiet = threading.BoundedSemaphore(CLIENTS), quiet
        super().__init__(address, Handler)

    def verify_request(self, request, client_address):
        return local_only(client_address[0])

    def handle_error(self, request, client_address):
        if not isinstance(sys.exc_info()[1], OSError):
            super().handle_error(request, client_address)


def selftest():
    server = Server(('127.0.0.1', 0), quiet=True)
    threading.Thread(target=server.serve_forever, daemon=True).start()

    def ask(request):
        with socket.create_connection(server.server_address, 5) as s:
            s.sendall(request)
            data = b''
            while part := s.recv(65536):
                data += part
        head, _, body = data.partition(b'\r\n\r\n')
        return (int(head.split()[1]) if head else 0), body

    def get(path):
        return ask(f'GET {path} HTTP/1.1\r\nHost: x\r\n\r\n'.encode())

    code, body = get('/speed?bytes=200000')
    assert code == 200 and len(body) == 200000 and body[:65536] == BLOCK
    for path in ('/', '/speed', '/speed?bytes=', '/speed?bytes=-1', '/speed?bytes=1&x=2', '/etc/passwd', '/../m9_speed.py',
                 '/speed/../m9_speed.py?bytes=5', '/%73peed?bytes=5'):
        assert get(path) == (404, b''), path
    for size in (0, LIMIT + 1):
        assert get(f'/speed?bytes={size}')[0] == 400
    assert ask(b'POST /speed?bytes=5 HTTP/1.1\r\nHost: x\r\nContent-Length: 0\r\n\r\n')[0] == 501
    held = [server.slots.acquire(blocking=False) for _ in range(CLIENTS)]
    assert all(held) and get('/speed?bytes=5')[0] == 503
    for _ in held:
        server.slots.release()
    assert get('/speed?bytes=5') == (200, BLOCK[:5])
    for address, good in (('192.168.1.5', 1), ('10.1.2.3', 1), ('172.31.0.1', 1), ('172.32.0.1', 0), ('127.0.0.1', 1),
                          ('8.8.8.8', 0), ('100.64.0.1', 0), ('0.0.0.0', 0), ('::1', 0)):
        assert local_only(address) == bool(good), address
    server.shutdown()
    print('PASS m9_speed: data, refusals, client limit, local addresses')


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--bind', help='local IPv4 of this computer (found automatically)')
    p.add_argument('--port', type=int, default=PORT)
    p.add_argument('--minutes', type=float, default=30, help='stop after this time (default 30)')
    p.add_argument('--selftest', action='store_true')
    a = p.parse_args()
    if a.selftest:
        return selftest()
    address = a.bind or local_address()
    try:
        if not local_only(address):
            raise ValueError
    except ValueError:
        sys.exit(f'No private IPv4 address ({address or "no network"}): give the Wi-Fi or Ethernet one with --bind')
    if not 1 <= a.port <= 65535 or not 0 < a.minutes <= 1440:
        sys.exit('Port 1-65535, minutes up to 1440')
    try:
        server = Server((address, a.port))
    except OSError as e:
        sys.exit(f'Cannot listen on {address}:{a.port}: {e.strerror}')
    shown = address if a.port == PORT else f'{address}:{a.port}'
    print(f'M9 speed test server. Address for the M9: {shown}\nStops in {a.minutes:g} min or with Ctrl+C.', flush=True)
    timer = threading.Timer(a.minutes * 60, server.shutdown)
    timer.daemon = True
    timer.start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    server.server_close()
    print('Stopped.')


if __name__ == '__main__':
    main()
