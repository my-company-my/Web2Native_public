#!/usr/bin/env bash
# Uso: todas.sh <plataforma>. Recorre todas las apps y falla al final si alguna falló.
# En Android cada app tiene un máximo (un cuelgue no deja la corrida sin resultados) y «transform» va primero.
PY=$(command -v python3 || command -v python); fail=0
apps=$(.github/ci/apps.sh); limite=()
if [ "$1" = android ]; then
  apps="transform $(printf '%s\n' $apps | grep -vx transform)"
  # INT: Python muestra dónde estaba y cierra bien (guarda logcat). Si no sale en 60 s, KILL.
  limite=(timeout -s INT -k 60 "${LIMITE:-20m}")
fi
for a in $apps; do
  PYTHONUTF8=1 ${limite[@]+"${limite[@]}"} "$PY" .github/ci/conduce.py "$1" "$a" || {
    c=$?; [ $c = 124 ] || [ $c = 137 ] && echo "$1/$a: CORTADA por pasar de ${LIMITE:-20m}"
    echo "::error::$1/$a con fallos"; fail=1; }
done
exit $fail
