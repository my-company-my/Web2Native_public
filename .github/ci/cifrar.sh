#!/usr/bin/env bash
# Uso: cifrar.sh <plataforma>. Cifra out/ con la clave pública. De tests/web solo quedan sin cifrar las líneas de resultado.
set -e -o pipefail
mkdir -p subir/web out
if [ -f out/web/app.log ]; then grep -a -E 'T [^ ]+ = |T FIN' out/web/app.log > "subir/web/$1.log" || true; fi
tar czf subir/resultados.tar.gz out
openssl smime -encrypt -binary -aes-256-cbc -in subir/resultados.tar.gz -outform DER -out "subir/$1.tar.gz.p7m" .github/ci/cifrado.pem
rm subir/resultados.tar.gz
