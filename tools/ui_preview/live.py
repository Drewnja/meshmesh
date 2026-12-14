#!/usr/bin/env python3
"""Interactive browser simulator of the LilyGO T5 e-paper interface (docs/t5.md).

Builds tools/ui_preview/build.sh t5 (the production src/Ui.cpp + T5 compositor on the host), starts it in "--live" mode
(tools/ui_preview/live.inc) and serves one page on http://127.0.0.1:PORT: the 960x540 panel image, mouse = touch, keyboard = text.
Python standard library only (PNG is written with zlib). Usage:
  .venv/bin/python tools/ui_preview/live.py [--lang en] [--port 8765] [--rebuild] [--no-build]
"""
import argparse, atexit, json, os, signal, struct, subprocess, sys, tempfile, threading, time, zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
BIN = os.path.join(ROOT, "artifacts", "ui-preview", "live", "preview-t5")
LANGS = "en ru uk es pt fr de it pl tr zh ja ko ar id".split()  # include/I18n.h order


def newest_source():
    t = 0
    for d, exts in (("src", (".cpp", ".inc", ".h")), ("include", (".h",)), ("tools/ui_preview", (".cpp", ".inc", ".h"))):
        for base, _, files in os.walk(os.path.join(ROOT, d)):
            for f in files:
                if f.endswith(exts):
                    t = max(t, os.path.getmtime(os.path.join(base, f)))
    return t


def build(force):
    if not force and os.path.exists(BIN) and os.path.getmtime(BIN) >= newest_source():
        return
    os.makedirs(os.path.dirname(BIN), exist_ok=True)
    print("building the T5 simulator (tools/ui_preview/build.sh t5) ...", flush=True)
    env = dict(os.environ, KEEP=BIN, KEEP_ONLY="1")
    r = subprocess.run(["sh", os.path.join(ROOT, "tools/ui_preview/build.sh"), "t5", tempfile.gettempdir()], env=env, cwd=ROOT)
    if r.returncode or not os.path.exists(BIN):
        sys.exit("build failed")


def png(pgm_path):
    """8-bit gray PNG from a P5 file (stdlib only)."""
    with open(pgm_path, "rb") as f:
        data = f.read()
    parts = data.split(b"\n", 1)
    w, h = (int(v) for v in parts[0].split()[1:3])
    px = parts[1]
    raw = b"".join(b"\x00" + px[y * w:(y + 1) * w] for y in range(h))
    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 1)) + chunk(b"IEND", b"")


class Sim:
    def __init__(self, lang):
        self.dir = tempfile.mkdtemp(prefix="t5live-")
        self.lock = threading.RLock()
        self.p = subprocess.Popen([BIN, "--live", lang, self.dir], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8", bufsize=1)
        self.last = {}
        self.updated = time.time()
        self.cache = {}  # (mode, refreshes) -> png

    def cmd(self, line):
        with self.lock:
            if self.p.poll() is not None:
                return {"ok": False, "error": "simulator exited"}
            line = line.replace("\n", " ").replace("\r", " ")
            self.p.stdin.write(line + "\n")
            self.p.stdin.flush()
            r = json.loads(self.p.stdout.readline() or '{"ok":false,"error":"no answer"}')
            if r.get("changed"):
                self.updated = time.time()
            self.last = r
            return r

    def state(self):
        with self.lock:
            r = self.cmd("frame")
            r["updated"] = self.updated
            r["server_time"] = time.time()
            return r

    def image(self, mode):
        with self.lock:
            r = self.cmd("frame")
            key = (mode, r.get("refreshes"), r.get("seq"))
            if key not in self.cache:
                self.cache = {key: png(os.path.join(self.dir, "frame.pgm" if mode == "raw" else "panel.pgm"))}
            return self.cache[key]

    def close(self):
        try:
            if self.p.poll() is None:
                self.p.stdin.write("quit\n"); self.p.stdin.flush(); self.p.wait(2)
        except Exception:
            pass
        if self.p.poll() is None:
            self.p.kill()
        for f in ("frame.pgm", "panel.pgm"):
            try: os.remove(os.path.join(self.dir, f))
            except OSError: pass
        try: os.rmdir(self.dir)
        except OSError: pass


PAGE = r"""<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>T5 simulator</title>
<style>
:root{color-scheme:light dark;--bg:#f2f2ef;--fg:#111;--card:#fff;--line:#bbb}
@media(prefers-color-scheme:dark){:root{--bg:#1b1b1b;--fg:#eee;--card:#262626;--line:#444}}
body{margin:0;background:var(--bg);color:var(--fg);font:14px system-ui,sans-serif}
main{max-width:1000px;margin:0 auto;padding:12px 16px}
#wrap{background:#fff;line-height:0;border:1px solid var(--line);touch-action:none;user-select:none;position:relative}
#panel{width:100%;aspect-ratio:960/540;image-rendering:pixelated;image-rendering:crisp-edges;display:block;cursor:pointer}
#wrap.portrait{width:min(100%,540px,46vh);aspect-ratio:540/960;margin:auto}
#wrap.portrait #panel{position:absolute;width:177.777778%;left:0;top:100%;transform-origin:top left;transform:rotate(-90deg)}
.bar{display:flex;flex-wrap:wrap;gap:6px;align-items:center;margin:8px 0}
button,select{font:inherit;padding:5px 10px;border:1px solid var(--line);border-radius:6px;background:var(--card);color:var(--fg)}
button:active{background:var(--line)}label{display:flex;gap:4px;align-items:center}
#info{font-family:ui-monospace,monospace;font-size:12px;opacity:.85}
#cap{position:fixed;left:-100px;top:0;width:10px;opacity:0}
</style>
<main>
<div id="wrap"><img id="panel" alt="T5 panel" draggable="false"></div>
<div class="bar">
 <button data-k="BOOT">BOOT short (BACK)</button><button data-k="BOOTHOLD">BOOT hold (HOME)</button>
 <button data-k="SIDE">Side short (lock)</button><button data-k="SIDEHOLD">Side hold</button>
 <button id="rot">Rotate 180°</button>
 <label>Lang <select id="lang"></select></label>
 <label><input type="checkbox" id="raw"> raw gray frame</label>
</div>
<div id="info">starting …</div>
<div class="bar" style="opacity:.7">Click = tap · long press = hold · drag = swipe · typing goes to the focused text field · Enter / Backspace / Esc = OK / DEL / BACK · arrows</div>
<textarea id="cap" autocapitalize="off" autocomplete="off" spellcheck="false"></textarea>
</main>
<script>
const $=s=>document.querySelector(s), img=$('#panel'), cap=$('#cap');
let portrait=false, rot=false, raw=false, lastRef=-1, busy=0;
const LANGS=%LANGS%; for(const l of LANGS){const o=document.createElement('option');o.value=o.textContent=l;$('#lang').append(o)}
async function cmd(line){const r=await fetch('/api/cmd',{method:'POST',body:line});return r.json()}
function show(){img.src='/frame.png?mode='+(raw?'raw':'panel')+'&r='+lastRef+'&t='+Date.now()}
function info(s){
  const age=Math.max(0,Math.round(s.server_time-s.updated));
  $('#info').textContent=`page ${s.page||'?'} · refreshes ${s.refreshes} · last change ${new Date(s.updated*1000).toLocaleTimeString()} (${age}s ago) · ${s.depth||''} · frame #${s.seq} · lang ${s.lang} · sim ${(s.ms/1000).toFixed(0)}s`+(s.ui&&s.ui.toast?` · toast: ${s.ui.toast}`:'');
  if(s.ui && portrait!==!!s.ui.t5_portrait){
    portrait=!!s.ui.t5_portrait;down=null;$('#wrap').classList.toggle('portrait',portrait)
  }
  if(s.refreshes!==lastRef){lastRef=s.refreshes;show()}
  rot=!!s.rotated; $('#rot').style.fontWeight=rot?'700':'400'; if($('#lang').value!==s.lang)$('#lang').value=s.lang;
}
async function poll(){if(busy)return;busy++;try{info(await (await fetch('/api/state')).json())}catch(e){$('#info').textContent='server not reachable'}busy--}
async function act(line){const r=await cmd(line);if(!r.ok&&r.error)console.log(line,r.error);poll()}
setInterval(poll,600);poll();
// pointer: tap / hold / swipe
let down=null;
function pt(e){
  const b=img.getBoundingClientRect(),x=(e.clientX-b.left)/b.width,y=(e.clientY-b.top)/b.height;
  const pixel=(v,n)=>Math.max(0,Math.min(n-1,Math.floor(v*n)));
  return portrait?[959-pixel(y,960),pixel(x,540)]:[pixel(x,960),pixel(y,540)]
}
img.addEventListener('pointerdown',e=>{down={p:pt(e),x:e.clientX,y:e.clientY,t:Date.now()};img.setPointerCapture(e.pointerId);cap.focus({preventScroll:true})});
img.addEventListener('pointerup',e=>{if(!down)return;const dx=e.clientX-down.x,dy=e.clientY-down.y,dt=Date.now()-down.t,b=img.getBoundingClientRect();
  const sc=(portrait?540:960)/b.width,d=Math.hypot(dx,dy)*sc;const [x,y]=down.p;down=null;
  if(d>40){const h=Math.abs(dx)>Math.abs(dy);const dir=h?(dx<0?'l':'r'):(dy<0?'u':'d');act('swipe '+(portrait?{l:'u',r:'d',u:'r',d:'l'}[dir]:dir))}
  else act((dt>600?'hold ':'tap ')+x+' '+y)});
img.addEventListener('pointercancel',()=>down=null);
document.querySelectorAll('[data-k]').forEach(b=>b.onclick=()=>act('key '+b.dataset.k));
$('#rot').onclick=()=>act('rotate '+(rot?0:1));
$('#lang').onchange=e=>act('lang '+e.target.value);
$('#raw').onchange=e=>{raw=e.target.checked;show()};
// keyboard
const KEYS={Enter:'OK',Backspace:'DEL',Escape:'BACK',ArrowUp:'UP',ArrowDown:'DOWN',ArrowLeft:'LEFT',ArrowRight:'RIGHT'};
document.addEventListener('keydown',e=>{if(e.target.tagName==='SELECT'||e.ctrlKey||e.metaKey||e.altKey||e.isComposing)return;
  if(KEYS[e.key]){e.preventDefault();act('key '+KEYS[e.key])}else if(!cap.matches(':focus'))cap.focus({preventScroll:true})});
function flush(){const v=cap.value;if(v){cap.value='';act('text '+v)}}
cap.addEventListener('input',e=>{if(!e.isComposing)flush()});cap.addEventListener('compositionend',flush);
cap.focus({preventScroll:true});
</script></html>
"""


def make_handler(sim):
    class H(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def send(self, code, body, ctype):
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            u = urlparse(self.path)
            if u.path == "/":
                self.send(200, PAGE.replace("%LANGS%", json.dumps(LANGS)).encode(), "text/html; charset=utf-8")
            elif u.path == "/frame.png":
                mode = parse_qs(u.query).get("mode", ["panel"])[0]
                self.send(200, sim.image("raw" if mode == "raw" else "panel"), "image/png")
            elif u.path == "/api/state":
                self.send(200, json.dumps(sim.state()).encode(), "application/json")
            elif u.path == "/api/cmd":  # GET ?line=tap 10 10, for curl
                self.send(200, json.dumps(sim.cmd(parse_qs(u.query).get("line", [""])[0])).encode(), "application/json")
            else:
                self.send(404, b"not found", "text/plain")

        def do_POST(self):
            if urlparse(self.path).path != "/api/cmd":
                return self.send(404, b"not found", "text/plain")
            n = int(self.headers.get("Content-Length", 0))
            line = self.rfile.read(n).decode("utf-8", "replace")
            self.send(200, json.dumps(sim.cmd(line)).encode(), "application/json")
    return H


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--lang", default="en", choices=LANGS)
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--rebuild", action="store_true", help="always build the simulator")
    ap.add_argument("--no-build", action="store_true", help="use the existing binary")
    a = ap.parse_args()
    if not a.no_build:
        build(a.rebuild)
    sim = Sim(a.lang)
    stop = threading.Event()

    def ticker():  # time passes: clocks, toasts and animations advance
        while not stop.wait(0.5):
            sim.cmd("tick 500")
    threading.Thread(target=ticker, daemon=True).start()
    srv = ThreadingHTTPServer(("127.0.0.1", a.port), make_handler(sim))

    def done(*_):
        stop.set(); sim.close()
    atexit.register(done)
    signal.signal(signal.SIGTERM, lambda *_: (done(), sys.exit(0)))
    print(f"T5 simulator: http://127.0.0.1:{a.port}/  (Ctrl-C to stop)", flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        srv.server_close(); done()


if __name__ == "__main__":
    main()
