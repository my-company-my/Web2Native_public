#!/usr/bin/env bash
# Uso: empaquetar.sh <w2n> <plataforma>. Un fallo en una app no detiene las demás.
W2N="$1"; fail=0
mkdir -p out dist
for a in $(.github/ci/apps.sh); do
  mkdir -p "out/$a"
  echo "== $a"
  "$W2N" package "build/apps/$a" --target "$2" -o "dist/$a" --yes 2>&1 | tee "out/$a/package.log"
  [ "${PIPESTATUS[0]}" = 0 ] || { echo "::error::package $a falló"; fail=1; }
  # Sin compilador, w2n usa el intérprete y solo avisa: aquí es un fallo.
  if grep -q -E "no va en código máquina|queda para el intérprete" "out/$a/package.log"; then echo "::error::$a no va en código máquina"; fail=1; fi
  cp build/app-aot/w2n.log "out/$a/aot.log" 2>/dev/null
done
exit $fail
