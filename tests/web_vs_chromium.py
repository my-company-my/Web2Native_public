# Compara la salida de tests/web/index.html en Web2Native con la de Chromium.
# Uso: python3 web_vs_chromium.py <programa sonda> [motor…]   (la sonda abre una app sin pantalla con reloj real)
import json, math, os, subprocess, sys
from playwright.sync_api import sync_playwright
import http.server, threading
here = os.path.dirname(os.path.abspath(__file__)); app = os.path.join(here, "web")
def parse(l): return dict(x[2:].split(" = ", 1) for x in l if x.startswith("T ") and " = " in x)
class Q(http.server.SimpleHTTPRequestHandler):
    def __init__(s, *a, **k): super().__init__(*a, directory=app, **k)
    def log_message(s, *a): pass
srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Q); threading.Thread(target=srv.serve_forever, daemon=True).start(); lines = []
with sync_playwright() as p:
    b = p.chromium.launch(args=["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"]); g = b.new_page(); g.on("console", lambda m: lines.append(m.text)); g.goto(f"http://127.0.0.1:{srv.server_port}/index.html")
    while "T FIN" not in lines: g.wait_for_timeout(100)
ref = parse(lines)
def close(a, b):  # los niveles de audio admiten 0.01 de diferencia; los píxeles, 2
    if isinstance(a, bool) or isinstance(b, bool) or type(a) is str or type(b) is str or a is None or b is None: return a == b
    if isinstance(a, list): return isinstance(b, list) and len(a) == len(b) and all(close(x, y) for x, y in zip(a, b))
    return isinstance(b, (int, float)) and abs(a - b) <= (2 if isinstance(a, int) and isinstance(b, int) and max(abs(a), abs(b)) > 2 and max(abs(a), abs(b)) < 256 else 0.0101)
def val(s):
    try: return json.loads(s)
    except ValueError: return s
bad = 0
for e in sys.argv[2:] or ["quickjs"]:
    r = subprocess.run([sys.argv[1], app, os.environ.get("MS", "9000"), e], capture_output=True, text=True); got = parse([x[5:] if x.startswith("log: ") else x for x in (r.stdout + r.stderr).splitlines()]); ok = 0
    for k, v in ref.items():
        if k in got and close(val(v), val(got[k])): ok += 1
        elif k == "wasm" and e == "quickjs" and got.get(k) == "sin WebAssembly": print("  quickjs · wasm: sin WebAssembly (límite conocido del motor, ver README)")
        else: bad += 1; print(f"  {e} · {k}\n    chromium:   {v[:260]}\n    web2native: {got.get(k, '(nada)')[:260]}")
    print(f"{e}: {ok}/{len(ref)} iguales a Chromium")
sys.exit(bad > 0)
