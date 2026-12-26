#!/usr/bin/env bash
# Uso: descifrar.sh <archivo.tar.gz.p7m> <clave_privada.pem> <carpeta nueva>
set -e -o pipefail
mkdir "$3"
openssl smime -decrypt -binary -inform DER -in "$1" -inkey "$2" -recip "$(dirname "$0")/cifrado.pem" | tar xzf - -C "$3"
