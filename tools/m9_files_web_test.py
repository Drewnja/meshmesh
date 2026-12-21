#!/usr/bin/env python3
"""Mock of the M9 file exchange (/files, POST /api/files) for checking web/m9-files.html in a browser.

  python3 tools/m9_files_web_test.py [--port 8099]   then open http://127.0.0.1:8099/files?lang=en
  python3 tools/m9_files_web_test.py --selftest      the API contract the page relies on, without a browser

Password: meshmesh. Files live in memory on a virtual SD card (root /SD); nothing is written to disk.
/meshmesh is protected (no changes), /meshmesh/keys is also private (files not readable).
"""
import argparse, base64, json, secrets, sys, threading, time, urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MAX = 64 * 1024 * 1024
LIST, CHUNK, PREVIEW = 12, 4096, 3072
CATS = ('maps', 'documents', 'media', 'archives', 'system', 'other')
AUTH = 'Basic ' + base64.b64encode(b'meshmesh:meshmesh').decode()


class Fs:
    def __init__(self):
        self.dirs = {'/', '/Docs', '/Docs/Old', '/maps', '/meshmesh', '/meshmesh/keys'}
        self.files = {'/readme.txt': b'MeshMesh files\n<b>not html</b>\n', '/Docs/map.png': bytes(30000),
                      '/maps/kazan.mmmap': bytes(900000), '/meshmesh/contacts.bin': bytes(5000),
                      '/meshmesh/keys/node.key': b'secret', '/page.html': b'<script>alert(1)</script>', '/Docs/long.txt': 'строка\n'.encode() * 1500}
        self.scan = None
        for i in range(15):
            self.files[f'/Docs/note-{i:02}.txt'] = f'note {i}\n'.encode() * (i + 1)
        self.uploads = {}
        self.lock = threading.Lock()

    @staticmethod
    def norm(p):
        if not isinstance(p, str) or not p.startswith('/') or '\\' in p or len(p) > 200:
            raise ValueError('bad_path')
        parts = [x for x in p.split('/') if x]
        if any(x in ('.', '..') for x in parts):
            raise ValueError('bad_path')
        return '/' + '/'.join(parts)

    def parent(self, p):
        q = p.rsplit('/', 1)[0] or '/'
        if q not in self.dirs:
            raise ValueError('not_found')
        return q

    def exists(self, p):
        return p in self.dirs or p in self.files

    def used(self):
        return sum(map(len, self.files.values())) + 4 * 1024 * 1024  # FAT, hidden and unreadable data

    @staticmethod
    def protected(p):
        return p == '/meshmesh' or p.startswith('/meshmesh/')

    @staticmethod
    def private(p):
        return p == '/meshmesh/keys' or p.startswith('/meshmesh/keys/')

    def guard(self, *ps):
        for p in ps:
            if p == '/' or self.protected(p):
                raise ValueError('protected')

    @staticmethod
    def category(p):
        x = p.rsplit('.', 1)[-1].lower()
        if p.startswith('/meshmesh/'):
            return 'system'
        if x in ('mmmap', 'mmt1') or p.startswith('/maps/'):
            return 'maps'
        if x in ('txt', 'md', 'json', 'csv', 'pdf', 'html'):
            return 'documents'
        if x in ('png', 'jpg', 'mp3', 'wav', 'mp4'):
            return 'media'
        return 'archives' if x in ('zip', 'gz', 'tar', 'bin', 'uf2') else 'other'

    def dirsize(self, d):
        return sum(len(b) for f, b in self.files.items() if f.startswith(d + '/'))

    def usage(self, restart):
        if restart or not self.scan:
            self.scan = time.monotonic()
        done = time.monotonic() - self.scan >= 1.5
        cat = dict.fromkeys(CATS, 0)
        files = list(self.files.items()) if done else list(self.files.items())[:len(self.files) // 2]
        for f, b in files:
            cat[self.category(f)] += len(b)
        return {'running': not done, 'done': done, 'skipped': 0, 'bytes': sum(cat.values()), 'files': len(files),
                'dirs': len(self.dirs) - 1, 'category': cat}

    def op(self, r):
        o = r.get('op')
        if o == 'list':
            p = self.norm(r.get('path'))
            if p not in self.dirs:
                raise ValueError('not_found')
            pre = '' if p == '/' else p
            known = self.scan is not None and self.usage(False)['done']
            fl = lambda q: {'protected': self.protected(q), 'private': self.private(q)}
            kids = sorted([{'name': d[len(pre) + 1:], 'size': self.dirsize(d) if known else None, 'dir': True, **fl(d)}
                           for d in self.dirs if d != p and d.rsplit('/', 1)[0] == pre]
                          + [{'name': f[len(pre) + 1:], 'size': len(b), 'dir': False, **fl(f)} for f, b in self.files.items() if f.rsplit('/', 1)[0] == pre],
                          key=lambda x: (not x['dir'], x['name']))
            off = int(r.get('offset', 0))
            return {'items': kids[off:off + LIST], 'more': off + LIST < len(kids), 'total': 16*1024**3, 'used': self.used(),
                    'protected': self.protected(p)}
        if o in ('usage', 'scan'):
            if self.norm(r.get('path', '/')) != '/':
                raise ValueError('bad_path')
            return self.usage(o == 'scan')
        if o == 'mkdir':
            p = self.norm(r.get('path')); self.parent(p); self.guard(p)
            if self.exists(p):
                raise ValueError('exists')
            self.dirs.add(p); return {'ok': True}
        if o == 'rename':
            p, to = self.norm(r.get('path')), self.norm(r.get('to')); self.parent(to); self.guard(p, to)
            if p == '/' or not self.exists(p):
                raise ValueError('not_found')
            if self.exists(to):
                raise ValueError('exists')
            if p in self.files:
                self.files[to] = self.files.pop(p)
            else:
                for d in [d for d in self.dirs if d == p or d.startswith(p + '/')]:
                    self.dirs.remove(d); self.dirs.add(to + d[len(p):])
                for f in [f for f in self.files if f.startswith(p + '/')]:
                    self.files[to + f[len(p):]] = self.files.pop(f)
            return {'ok': True}
        if o == 'remove':
            p = self.norm(r.get('path')); self.guard(p)
            if p in self.files:
                del self.files[p]
            elif p in self.dirs and p != '/':
                if any(x.startswith(p + '/') for x in list(self.dirs) + list(self.files)):
                    raise ValueError('not_empty')
                self.dirs.remove(p)
            else:
                raise ValueError('not_found')
            return {'ok': True}
        if o == 'begin':
            p = self.norm(r.get('path')); self.parent(p); self.guard(p); size = int(r.get('size', -1))
            if self.exists(p):
                raise ValueError('exists')
            if not 0 <= size <= MAX:
                raise ValueError('too_big')
            t = secrets.token_hex(8); self.uploads[t] = [p, size, bytearray()]
            return {'token': t}
        if o in ('append', 'finish', 'cancel'):
            u = self.uploads.get(r.get('token'))
            if not u:
                raise ValueError('bad_token')
            if o == 'cancel':
                del self.uploads[r['token']]; return {'ok': True}
            if o == 'append':
                data = base64.b64decode(r.get('data', ''), validate=True)
                if r.get('offset') != len(u[2]) or len(data) > CHUNK or len(u[2]) + len(data) > u[1]:
                    raise ValueError('bad_offset')
                u[2] += data; return {'ok': True}
            if len(u[2]) != u[1] or self.exists(u[0]):
                raise ValueError('bad_size')
            self.files[u[0]] = bytes(u[2]); del self.uploads[r['token']]; return {'ok': True}
        if o == 'read':
            p = self.norm(r.get('path'))
            if p not in self.files:
                raise ValueError('not_found')
            if self.private(p):
                raise ValueError('private')
            b, off = self.files[p], int(r.get('offset', 0))
            n = CHUNK
            if r.get('preview'):
                if off or self.category(p) != 'documents' or p.endswith(('.html', '.htm')):
                    raise ValueError('bad_path')
                n = PREVIEW
            return {'size': len(b), 'data': base64.b64encode(b[off:off + n]).decode()}
        raise ValueError('bad_op')


def dictionary(lang):
    f = ROOT / 'i18n/web' / f'{lang}.json'
    if not f.is_file():
        return None
    d = {k: v for k, v in json.loads(f.read_text()).items() if v}
    return ('globalThis.MeshMeshWebDict=' + json.dumps(d, ensure_ascii=False) + ';').encode()


def handler(fs, disabled=False):
    class H(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def send(self, code, body, ctype='application/json'):
            if isinstance(body, dict):
                body = json.dumps(body).encode()
            self.send_response(code)
            self.send_header('Content-Type', ctype); self.send_header('Cache-Control', 'no-store')
            self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)

        def do_GET(self):
            path = self.path.split('?')[0]
            if path == '/files':
                return self.send(200, (ROOT / 'web/m9-files.html').read_bytes(), 'text/html; charset=utf-8')
            if path.startswith('/i18n/') and path.endswith('.js'):
                js = dictionary(path[6:-3])
                if js:
                    return self.send(200, js, 'application/javascript; charset=utf-8')
            self.send(404, {'error': 'not_found'})

        def do_POST(self):
            if self.path != '/api/files':
                return self.send(404, {'error': 'not_found'})
            if self.headers.get('Authorization') != AUTH:
                return self.send(401, {'error': 'auth'})
            if self.headers.get('X-M9-Files') != '1':
                return self.send(400, {'error': 'header'})
            if disabled:
                return self.send(403, {'error': 'disabled'})
            try:
                r = json.loads(self.rfile.read(int(self.headers.get('Content-Length', 0))))
                with fs.lock:
                    return self.send(200, fs.op(r))
            except (ValueError, KeyError, TypeError) as e:
                return self.send(400, {'error': str(e) if isinstance(e, ValueError) and str(e).isidentifier() else 'bad_request'})
    return H


def selftest():
    srv = ThreadingHTTPServer(('127.0.0.1', 0), handler(Fs()))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    base = f'http://127.0.0.1:{srv.server_address[1]}'

    def call(body, auth=AUTH):
        req = urllib.request.Request(base + '/api/files', json.dumps(body).encode(),
                                     {'Authorization': auth, 'X-M9-Files': '1', 'Content-Type': 'application/json'})
        try:
            with urllib.request.urlopen(req) as r:
                return r.status, json.loads(r.read())
        except urllib.error.HTTPError as e:
            return e.code, json.loads(e.read())

    page = urllib.request.urlopen(base + '/files').read().decode()
    for needle in ("'X-M9-Files':'1'", "cache:'no-store'", "'meshmesh:'", '/api/files', '/i18n/'):
        assert needle in page, needle
    assert 'http://' not in page.replace('http://www.w3.org', '') and 'https://' not in page, 'external request'
    assert call({'op': 'list', 'path': '/'}, 'Basic eDp4')[0] == 401
    s, j = call({'op': 'list', 'path': '/Docs', 'offset': 0})
    assert s == 200 and len(j['items']) == 12 and j['more'] and j['total'] == 16*1024**3, j
    assert len(call({'op': 'list', 'path': '/Docs', 'offset': 12})[1]['items']) == 6
    data = bytes(range(256)) * 100
    t = call({'op': 'begin', 'path': '/a.bin', 'size': len(data)})[1]['token']
    for off in range(0, len(data), CHUNK):
        assert call({'op': 'append', 'token': t, 'offset': off, 'data': base64.b64encode(data[off:off + CHUNK]).decode()})[0] == 200
    assert call({'op': 'finish', 'token': t}) == (200, {'ok': True})
    got, off = b'', 0
    while True:
        r = call({'op': 'read', 'path': '/a.bin', 'offset': off})[1]
        part = base64.b64decode(r['data']); got += part; off += len(part)
        if not part or off >= r['size']:
            break
    assert got == data
    assert call({'op': 'begin', 'path': '/a.bin', 'size': 1}) == (400, {'error': 'exists'})
    assert call({'op': 'mkdir', 'path': '/New'})[0] == 200
    assert call({'op': 'rename', 'path': '/a.bin', 'to': '/New/b.bin'})[0] == 200
    assert call({'op': 'remove', 'path': '/New'}) == (400, {'error': 'not_empty'})
    assert call({'op': 'list', 'path': '/../x'}) == (400, {'error': 'bad_path'})
    for needle in ('/SD', "'usage'", "'scan'", 'preview:true', '.textContent=t', 'protected', 'private', '3072'):
        assert needle in page, needle
    assert 'innerHTML=t' not in page and 'srcdoc' not in page and '<iframe' not in page, 'preview must stay plain text'
    root = call({'op': 'list', 'path': '/'})[1]
    assert root['protected'] is False and all(isinstance(x['protected'], bool) and isinstance(x['private'], bool) for x in root['items'])
    s, u = call({'op': 'usage', 'path': '/'})
    assert s == 200 and u['running'] and not u['done'] and set(u['category']) == set(CATS), u
    assert any(x['dir'] and x['size'] is None for x in call({'op': 'list', 'path': '/'})[1]['items'])
    time.sleep(1.6)
    u = call({'op': 'usage', 'path': '/'})[1]
    assert u['done'] and u['bytes'] == sum(u['category'].values()) and u['files'] == 23 and u['dirs'] >= 5, u
    root = call({'op': 'list', 'path': '/'})[1]
    assert root['used'] > u['bytes'] and all(isinstance(x['size'], int) for x in root['items']), root
    assert call({'op': 'scan', 'path': '/'})[1]['running']
    m = call({'op': 'list', 'path': '/meshmesh'})[1]
    assert m['protected'] and all(x['protected'] for x in m['items'])
    assert call({'op': 'remove', 'path': '/meshmesh/contacts.bin'}) == (400, {'error': 'protected'})
    assert call({'op': 'begin', 'path': '/meshmesh/x.txt', 'size': 1}) == (400, {'error': 'protected'})
    assert call({'op': 'rename', 'path': '/readme.txt', 'to': '/meshmesh/r.txt'}) == (400, {'error': 'protected'})
    assert call({'op': 'list', 'path': '/meshmesh/keys'})[0] == 200
    assert call({'op': 'read', 'path': '/meshmesh/keys/node.key', 'offset': 0}) == (400, {'error': 'private'})
    pv = call({'op': 'read', 'path': '/Docs/note-14.txt', 'offset': 0, 'preview': True})[1]
    assert len(base64.b64decode(pv['data'])) == 120 and pv['size'] == 120
    pv = call({'op': 'read', 'path': '/Docs/long.txt', 'offset': 0, 'preview': True})[1]
    assert len(base64.b64decode(pv['data'])) == PREVIEW < pv['size']
    assert call({'op': 'read', 'path': '/page.html', 'offset': 0, 'preview': True})[0] == 400
    srv.shutdown()
    print('PASS m9-files mock API')


if __name__ == '__main__':
    a = argparse.ArgumentParser()
    a.add_argument('--port', type=int, default=8099)
    a.add_argument('--disabled', action='store_true', help='answer 403 like a board with the exchange off')
    a.add_argument('--selftest', action='store_true')
    o = a.parse_args()
    if o.selftest:
        sys.exit(selftest())
    print(f'http://127.0.0.1:{o.port}/files  (password meshmesh)')
    ThreadingHTTPServer(('127.0.0.1', o.port), handler(Fs(), o.disabled)).serve_forever()
