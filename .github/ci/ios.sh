#!/usr/bin/env bash
# Compila cada paquete de iOS, lo instala en un simulador y corre el recorrido.
set -o pipefail
fail=0; ROOT="$PWD"
RUNTIME=$(xcrun simctl list runtimes -j | python3 -c 'import json,sys; r=[x for x in json.load(sys.stdin)["runtimes"] if x["isAvailable"] and x["platform"]=="iOS" and x["version"].startswith("18")]; print(sorted(r,key=lambda x:x["version"])[-1]["identifier"])')
UDID=$(xcrun simctl create w2n "iPhone 16" "$RUNTIME")
xcrun simctl boot "$UDID" && xcrun simctl bootstatus "$UDID" -b
(cd .github/ci/ios && xcodegen generate)
# El simulador no compila el código exclusivo del dispositivo (IOSurface con OpenGL ES). Se compila una app para iPhone, sin firmar.
echo "== scene (dispositivo)"; mkdir -p out/internas
if ! (cd "$(ls -d dist/scene/*-ios | head -1)" && cmake -G Xcode -B build-dispositivo -DCMAKE_SYSTEM_NAME=iOS && cmake --build build-dispositivo --config Release -- -sdk iphoneos CODE_SIGNING_ALLOWED=NO -quiet) > out/internas/dispositivo.log 2>&1; then
  echo "::error::scene no compiló para iPhone"; grep -E "error:|Error" out/internas/dispositivo.log | head -40; fail=1
fi
echo "== prueba de texto"
if (cd "$(ls -d dist/web/*-ios | head -1)" && cmake -G Xcode -B build-texto -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphonesimulator -DW2N_TESTS=ON && cmake --build build-texto --config Release --target w2n_apple_text -- -sdk iphonesimulator CODE_SIGNING_ALLOWED=NO -quiet) > out/internas/texto-build.log 2>&1; then
  xcrun simctl spawn "$UDID" "$(find "$PWD"/dist/web/*-ios/build-texto -name w2n_apple_text -type f | head -1)" | tee out/internas/texto.log || { echo "::error::ios: prueba de texto con fallos"; fail=1; }
else
  echo "::error::ios: la prueba de texto no compiló"; grep -E "error:|Error" out/internas/texto-build.log | head -20; fail=1
fi
for a in $(.github/ci/apps.sh); do
  echo "== $a"
  mkdir -p "out/$a"
  dir=$(ls -d dist/$a/*-ios 2>/dev/null | head -1)
  [ -n "$dir" ] || { echo "::error::ios/$a sin paquete"; fail=1; continue; }
  if ! (cd "$dir" && cmake -G Xcode -B build -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphonesimulator \
        && cmake --build build --config Release -- -sdk iphonesimulator CODE_SIGNING_ALLOWED=NO -quiet) > "out/$a/build.log" 2>&1; then
    echo "::error::ios/$a no compiló"; grep -E "error:|Error" "out/$a/build.log" | head -40; fail=1; continue
  fi
  app=$(find "$dir/build" -name '*.app' -type d | head -1)
  id=$(/usr/libexec/PlistBuddy -c 'Print CFBundleIdentifier' "$app/Info.plist")
  exe=$(/usr/libexec/PlistBuddy -c 'Print CFBundleExecutable' "$app/Info.plist"); [ -n "$exe" ] && [ -x "$app/$exe" ] || { echo "::error::ios/$a: CFBundleExecutable «$exe» no existe en el paquete"; fail=1; }
  xcrun simctl install "$UDID" "$app" || { echo "::error::ios/$a no se instaló"; fail=1; continue; }
  # Registro de la consola: se abre una vez desde simctl para capturar la salida de la app.
  xcrun simctl launch --console-pty "$UDID" "$id" > "out/$a/app.log" 2>&1 &
  launch=$!
  sleep $([ "$a" = web ] || [ "$a" = aot ] && echo 45 || echo 8)
  xcrun simctl terminate "$UDID" "$id" 2>/dev/null; kill $launch 2>/dev/null
  TEST_RUNNER_APP="$a" TEST_RUNNER_APP_ID="$id" TEST_RUNNER_PASOS="$ROOT/build/pasos.json" TEST_RUNNER_OUT="$ROOT/out/$a" \
    xcodebuild test -project .github/ci/ios/Conductor.xcodeproj -scheme Conductor -destination "id=$UDID" CODE_SIGNING_ALLOWED=NO > "out/$a/xcuitest.log" 2>&1 \
    || { echo "::error::ios/$a con fallos"; fail=1; }
  cat "out/$a/pasos.log" 2>/dev/null || grep -E "error:|failed" "out/$a/xcuitest.log" | head -30
  xcrun simctl spawn "$UDID" log show --last 5m --style compact --predicate "processImagePath CONTAINS '$(basename "$app" .app)'" > "out/$a/sistema.log" 2>&1
  xcrun simctl uninstall "$UDID" "$id"
done
exit $fail
