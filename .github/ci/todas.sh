#!/usr/bin/env bash
# Uso: todas.sh <plataforma>. Recorre todas las apps y falla al final si alguna falló.
# En Android cada app tiene un máximo (un cuelgue no deja la corrida sin resultados) y «transform» va primero.
PY=$(command -v python3 || command -v python); fail=0
apps=$(.github/ci/apps.sh); limite=()
if [ "$1" = android ]; then
  apps="transform $(printf '%s\n' $apps | grep -vx transform)"
  # INT: Python muestra dónde estaba y cierra bien (guarda logcat). Si no sale en 60 s, KILL.
  limite=(timeout -s INT -k 60 "${LIMITE:-20m}")
  # build/al_final_android (lo pone el repositorio de apps): las que pueden tumbar el emulador, al final.
  if [ -f build/al_final_android ]; then
    apps="$(printf '%s\n' $apps | grep -vxFf build/al_final_android) $(printf '%s\n' $apps | grep -xFf build/al_final_android)"
  fi
fi
for a in $apps; do
  registro=
  if [ "$1" = android ]; then  # log del sistema de Android mientras corre la app
    mkdir -p "out/$a"; adb logcat -v threadtime > "out/$a/sistema.log" 2>&1 & registro=$!
  fi
  PYTHONUTF8=1 ${limite[@]+"${limite[@]}"} "$PY" .github/ci/conduce.py "$1" "$a" || {
    c=$?; [ $c = 124 ] || [ $c = 137 ] && echo "$1/$a: CORTADA por pasar de ${LIMITE:-20m}"
    echo "::error::$1/$a con fallos"; fail=1; }
  if [ -n "$registro" ]; then
    kill "$registro" 2>/dev/null; wait "$registro" 2>/dev/null
    if ! timeout 30 adb shell true >/dev/null 2>&1; then  # emulador perdido: qué dice la máquina anfitriona
      echo "== emulador perdido tras $a"; free -m; df -h /; pgrep -af 'qemu|emulator' | cut -c1-200
      sudo -n dmesg 2>/dev/null | tail -n 60
    fi
  fi
done
exit $fail
