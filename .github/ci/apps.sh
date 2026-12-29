#!/usr/bin/env bash
# Escribe las apps preparadas: primero las privadas y al final las de tests/.
for d in build/apps/*/; do a=$(basename "$d"); case $a in aot|scene|transform|web) ;; *) echo "$a";; esac; done
printf 'aot\nscene\ntransform\nweb\n'
