#!/usr/bin/env bash
# Uso: callado.sh <nombre> <comando…>. Los registros de un repositorio público los ve cualquiera:
# toda la salida va a out/internas/<nombre>.log, que después se sube cifrado.
n=$1; shift
mkdir -p out/internas
"$@" > "out/internas/$n.log" 2>&1
r=$?
if [ $r = 0 ]; then echo "$n: correcto"; else echo "::error::$n falló (código $r). Los detalles están en los resultados cifrados."; fi
exit $r
