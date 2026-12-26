"""Compara con Chromium la salida de tests/web en cada plataforma. Usa tests/web_vs_chromium.py sin cambiarlo:
la «sonda» que recibe solo vuelve a imprimir el registro que dejó la app en esa plataforma."""
import glob, os, stat, subprocess, sys, tempfile
logs = sorted(glob.glob("resultados/*.log"))
failed = False
for log in logs:
    plat = os.path.basename(log)[:-4]
    lines = open(log, encoding="utf-8", errors="replace").read().splitlines()
    lines = [l[l.index("T "):] for l in lines if "T " in l and (" = " in l or l.rstrip().endswith("T FIN"))]
    with tempfile.NamedTemporaryFile("w", delete=False, suffix=".txt", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    replay = f.name + ".sh"
    open(replay, "w").write(f"#!/bin/sh\ncat '{f.name}'\n")
    os.chmod(replay, stat.S_IRWXU)
    print(f"===== {plat} ({len(lines)} líneas)", flush=True)
    failed |= subprocess.run([sys.executable, "tests/web_vs_chromium.py", replay, "quickjs"]).returncode != 0
print("registros comparados:", len(logs))
sys.exit(failed or not logs)
