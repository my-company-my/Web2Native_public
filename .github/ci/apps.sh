#!/usr/bin/env bash
# Escribe las apps preparadas: primero las privadas y al final las de tests/.
for d in build/apps/*/; do a=$(basename "$d"); case $a in scene|transform|web) ;; *) echo "$a";; esac; done
printf 'scene\ntransform\nweb\n'
