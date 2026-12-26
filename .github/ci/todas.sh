#!/usr/bin/env bash
# Uso: todas.sh <plataforma>. Recorre todas las apps y falla al final si alguna falló.
PY=$(command -v python3 || command -v python); fail=0
for a in $(.github/ci/apps.sh); do
  PYTHONUTF8=1 "$PY" .github/ci/conduce.py "$1" "$a" || { echo "::error::$1/$a con fallos"; fail=1; }
done
exit $fail
