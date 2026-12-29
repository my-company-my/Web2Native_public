#!/usr/bin/env bash
# Prepara las apps en una copia (build/apps) y junta sus recorridos en build/pasos.json.
# Si el workflow descargó las apps privadas en privado/, se prueban también.
set -e
PY=$(command -v python3 || command -v python)
rm -rf build/apps && mkdir -p build/apps
# Las pruebas internas que son apps: se empaquetan igual que las demás.
cp -R tests/scene build/apps/scene
cp -R tests/web build/apps/web
cp -R tests/aot build/apps/aot
cp -R tests/transform build/apps/transform
printf '{ "name": "Transforms", "id": "com.web2native.transforms", "version": "1.0.0", "main": "index.html", "window": { "width": 380, "height": 440 } }\n' > build/apps/transform/w2n.json
printf '{ "name": "Escena", "id": "com.web2native.escena", "version": "1.0.0", "main": "index.html", "window": { "width": 420, "height": 440 } }\n' > build/apps/scene/w2n.json
printf '{ "name": "PruebaWeb", "id": "com.web2native.pruebaweb", "version": "1.0.0", "main": "index.html", "window": { "width": 800, "height": 600 } }\n' > build/apps/web/w2n.json
if [ -f privado/preparar.sh ]; then . privado/preparar.sh; fi
"$PY" -I - <<'PY'
import json, os
pasos = {}
for f in (".github/ci/pasos.json", "privado/pasos.json"):
    if os.path.exists(f):
        pasos.update(json.load(open(f, encoding="utf-8")))
json.dump(pasos, open("build/pasos.json", "w", encoding="utf-8"), ensure_ascii=False)
PY
