"""Uso: aot.py <plataforma>. Compara la salida de tests/aot en la app empaquetada (código máquina) con la del intérprete en Linux."""
import sys
sys.stdout.reconfigure(encoding="utf-8")
def lee(f): return [l[l.index("T "):].rstrip() for l in open(f, encoding="utf-8", errors="replace").read().splitlines() if "T " in l]
try: app = lee("out/aot/app.log")
except OSError as e: app = [str(e)]
app = set(app); esperado = lee("tests/aot/esperado.txt"); faltan = [l for l in esperado if l not in app]
for l in faltan: n = l[:l.find(" ", 8)]; print("✗ esperado:", l[:300], *["\n  salió:   " + x[:300] for x in app if x.startswith(n)][:2])
print(f"{sys.argv[1]}: {len(faltan)} diferencias en {len(esperado)} líneas"); sys.exit(bool(faltan) or not esperado)
