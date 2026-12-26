#!/usr/bin/env bash
adb shell settings put global window_animation_scale 0
adb shell settings put system screen_off_timeout 1800000
adb shell input keyevent 82
# Los avisos «isn't responding» del emulador (p. ej. Quickstep) tapan la app. Los de las apps probadas
# siguen quedando en logcat como «ANR in com.web2native…».
adb shell settings put global hide_error_dialogs 1
# El emulador recién arrancado está muy cargado: se espera antes de medir nada.
sleep 120
exec bash .github/ci/todas.sh android
