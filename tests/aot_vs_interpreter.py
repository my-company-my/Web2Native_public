#!/usr/bin/env python3
"""Compara una app en el intérprete con la misma app en código máquina, y prueba --js-aot-only.
Uso: aot_vs_interpreter.py <w2n> <w2n_probe> <carpeta de compilación> [opciones de cmake...]"""
import os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
w2n, sonda, comp, extra = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3]), sys.argv[4:]
AMB, MS, malas = {**os.environ, "W2N_HOME": RAIZ}, "4000", 0
def corre(exe, app):
    r = subprocess.run([exe, app, MS, "quickjs"], capture_output=True, text=True, timeout=120)
    return [re.sub(r"blob:w2n/[\w-]+|\d+(\.\d+)? ms", "…", x) for x in (r.stdout + r.stderr).splitlines()] + [f"salida {r.returncode}"]
def empaqueta(app, solo):
    d = tempfile.mkdtemp(prefix="w2n_aot_"); r = subprocess.run([w2n, "package", app, "--target", "android", "-o", d] + ["--js-aot-only"] * solo, capture_output=True, text=True, env=AMB)
    return d, r.returncode, r.stdout + r.stderr
def busca(d, n): return next(os.path.join(a, n) for a, c, f in os.walk(d) if n in f or n in c)
def compila(d, solo):
    b = os.path.join(comp, "solo" if solo else "aot"); c = os.path.join(b, "gen"); os.makedirs(b, exist_ok=True); shutil.rmtree(c, True); shutil.copytree(busca(d, "aot"), c)
    subprocess.run(["cmake", "-S", RAIZ, "-B", b, "-DCMAKE_BUILD_TYPE=Release", "-DW2N_AOT_DIR=" + c, *extra], check=True, stdout=subprocess.DEVNULL); subprocess.run(["cmake", "--build", b, "--target", "w2n_probe", "--parallel", "4"], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); return os.path.join(b, "w2n_probe")
def di(ok, t):
    global malas; malas += not ok; print(("✓ " if ok else "✗ ") + t)
def compara(t, a, b):
    di(a == b, f"{t}: {len(a)} líneas"); [print(f"    intérprete: {x[:300]}\n    máquina:    {y[:300]}") for x, y in zip(a + [""] * len(b), b + [""] * len(a)) if x != y][:12]
AOT, WEB = os.path.join(RAIZ, "tests/aot"), os.path.join(RAIZ, "tests/web")
for app in (AOT, WEB):
    d, rc, t = empaqueta(app, False); di(rc == 0 and "queda para el intérprete" not in t, "package " + os.path.basename(app) + ": " + (re.search(r"JavaScript: .*", t) or [t])[0]); exe = compila(d, False); a, b = corre(sonda, app), corre(exe, app); di(app != AOT or "log: T fin" in a, "la prueba llega al final"); compara("código máquina, " + os.path.basename(app), a, b); shutil.rmtree(d)
# --js-aot-only: rechaza lo dinámico
def rechazo(html, espera):
    with tempfile.TemporaryDirectory() as d:
        open(d + "/w2n.json", "w").write('{"name":"T"}'); open(d + "/index.html", "w").write(html); s, rc, t = empaqueta(d, True); shutil.rmtree(s); return (rc != 0) == espera and (not espera or "--js-aot-only no permite" in t), html, t
CASOS = [("<script>if (window.nunca) eval('1')</script>", True), ("<script>(0, eval)('1')</script>", True), ("<script>new Function('return 1')</script>", True), ("<script>window.Function('return 1')()</script>", True), ("<script>setTimeout('x()', 5)</script>", True), ("<script>window.setInterval('x' + y, 5)</script>", True), ("<a href='javascript:void 0'>x</a>", True), ("<p onclick=\"eval('1')\">x</p>", True), ("<script>let x = ;</script>", True),
         ("<script>setTimeout(() => 1, 5); setTimeout(f, 5); f instanceof Function; Function.prototype.call; o.eval('x')</script><p onclick='f()'>", False)]
with ThreadPoolExecutor(4) as p:
    for ok, h, t in p.map(lambda c: rechazo(*c), CASOS): di(ok, "--js-aot-only: " + h + ("" if ok else "\n" + t))
# --js-aot-only: la misma app sin eval
with tempfile.TemporaryDirectory() as d:
    app = d + "/app"; shutil.copytree(AOT, app); f = app + "/js/lenguaje.js"; s = open(f).read(); n = "\n".join(x for x in s.split("\n") if not x.startswith(('prueba("eval directo', 'prueba("toString"'))); open(f, "w").write(n); g, rc, t = empaqueta(app, True); di(rc == 0, "package --js-aot-only: " + t.strip().split("\n")[-2] if rc == 0 else t)
    if rc == 0:
        exe = compila(g, True); a, b = corre(sonda, app), corre(exe, busca(g, "app.w2n")); compara("solo código máquina", a, b); datos = open(busca(g, "app.w2n"), "rb").read(); di(b"desborde de pila" not in datos, "el paquete no contiene el texto de los guiones"); di(b"AbortController" not in b"".join(re.findall(rb"class [\x20-\x7e]{40,}", open(exe, "rb").read())), "el ejecutable no contiene el texto de las bibliotecas"); shutil.rmtree(g)
print("todo correcto" if not malas else f"{malas} fallos"); sys.exit(malas > 0)
