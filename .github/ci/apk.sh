#!/usr/bin/env bash
# Compila el APK de cada paquete de Android.
fail=0
for a in $(.github/ci/apps.sh); do
  echo "== $a"; mkdir -p out/$a
  (cd dist/$a/*-android && gradle assembleDebug --no-daemon) > out/$a/build.log 2>&1 || { echo "android/$a no compiló"; grep -E "error|FAIL|wrong" out/$a/build.log | head -40; fail=1; }
done
exit $fail
