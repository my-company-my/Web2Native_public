#!/usr/bin/env bash
# Uso: empaquetar.sh <w2n> <plataforma>. Un fallo en una app no detiene las demás.
W2N="$1"; fail=0
mkdir -p out dist
for a in $(.github/ci/apps.sh); do
  mkdir -p "out/$a"
  echo "== $a"
  "$W2N" package "build/apps/$a" --target "$2" -o "dist/$a" --yes 2>&1 | tee "out/$a/package.log"
  [ "${PIPESTATUS[0]}" = 0 ] || { echo "::error::package $a falló"; fail=1; }
done
exit $fail
