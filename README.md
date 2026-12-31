# Web2Native

Abre HTML, CSS y JavaScript tal cual y crea **vistas nativas**. No usa un navegador ni un WebView.

- Un `<button>` es un `NSButton`, `UIButton`, `MaterialButton` o `Button` de WinUI.
- Sin CSS, la página tiene el estilo del sistema: SF, Material 3 o Fluent con Mica.
- Cada bloque es una vista. El texto inline es un rango dentro de una sola vista de texto.
- `appearance: auto` conserva el aspecto nativo. `appearance: none` lo quita y deja el CSS al mando.

## Uso

```sh
w2n new mi-app                         # crea un proyecto
w2n new mi-app --react                 # crea un proyecto con React
w2n run mi-app                         # abre los archivos sin compilar
w2n check mi-app                       # lista el CSS que no se soporta
w2n compile mi-app -o app.w2n          # genera el binario
w2n package mi-app --target macos      # macos, ios, android o windows
w2n package mi-app --js-aot-only       # sin compilador de JavaScript dentro de la app
w2n export mi-app --to storyboard      # storyboard, storyboard-runtime, android-xml, xaml, swiftui
```

`w2n export` acepta `--page`, `--size 390x844` y `--dark`. Exporta la página antes de ejecutar JavaScript.
La salida avisa de cada cosa que el formato no puede guardar.

## React, TypeScript y npm

`w2n` compila con esbuild. No hace falta configurar nada. Necesita Node.js 18 o posterior.

- Forma 1: un `index.html` que carga un `.jsx`, `.tsx` o `.ts`: `<script type="module" src="./main.jsx"></script>`.
- Forma 2: `"main": "App.jsx"` en `w2n.json`. El archivo exporta el componente (`export default`) y `w2n` crea la página.

La compilación ocurre en `run`, `check`, `compile`, `package`, `export` y `dump`. El resultado queda en `.w2n/app`. El paquete final contiene el resultado y no los fuentes ni `node_modules`.

- Si faltan paquetes, `w2n` muestra la lista, pregunta y ejecuta `npm install`. Con `--yes` no pregunta. Sin terminal y sin `--yes`, se detiene.
- `w2n run` recarga la página completa cuando guardas un archivo. Si el código tiene un error, lo muestra y conserva la última versión que funcionó.
- Tailwind se activa con `"tailwind": true` en `w2n.json` o con `tailwindcss` en `package.json`. Se probó con las versiones 3 y 4 (la 4 necesita `@tailwindcss/postcss`).

## Compilar

Todas las plataformas necesitan CMake 3.20 y un compilador con C++20.

**macOS 14 o posterior** (bastan las Command Line Tools):

```sh
cmake -B build && cmake --build build -j
./build/w2n run examples/sistema
```

**iOS 17 o posterior** (necesita Xcode):

```sh
w2n package mi-app --target ios -o dist
cd dist/MiApp-ios && cmake -G Xcode -B build -DCMAKE_SYSTEM_NAME=iOS && open build/*.xcodeproj
```

**Android 10 o posterior** (necesita el SDK y el NDK):

```sh
w2n package mi-app --target android -o dist
cd dist/MiApp-android && gradle assembleDebug
```

**Windows 10 u 11** (Visual Studio 2022 y SDK 10.0.22621). CMake descarga el Windows App SDK desde NuGet:

```bat
cmake -B build -A x64 && cmake --build build --config Release
build\Release\w2n.exe run examples\sistema
```

El equipo donde se abre la app necesita [Windows App Runtime 1.6](https://learn.microsoft.com/windows/apps/windows-app-sdk/downloads). Si falta, Windows muestra un aviso con el enlace de descarga.

Mica solo existe en Windows 11. En Windows 10 el fondo es sólido. `-DW2N_CLI_ONLY=ON` compila la CLI sin ventana.

Para empaquetar macOS o Windows desde otro sistema, copia el ejecutable en `runtimes/macos/w2n` o `runtimes/windows/`, junto a la CLI.
Si mueves el código, indica su carpeta con `W2N_HOME`: los proyectos de iOS y Android lo compilan.

## Motor de JavaScript

El motor es QuickJS-ng en todas las plataformas. Con `--js system` (o `"js": "system"` en `w2n.json`) se usa JavaScriptCore en macOS e iOS, y V8 en Android y Windows.
WebAssembly solo existe con `--js system`. Con QuickJS, la consola muestra un aviso.
La CLI de escritorio debe compilarse con `-DW2N_SYSTEM_JS=ON`. V8 necesita además `-DW2N_V8_DIR=<carpeta con include/ y lib/>`.

### Código máquina

`w2n package` compila el JavaScript con anticipación: cada función pasa a bytecode de QuickJS, después a C y después a código máquina. No hay que configurar nada.

- Se compila todo lo que está en el paquete: `<script>`, módulos, workers, `AudioWorklet`, atributos `onclick` y las bibliotecas de Web2Native.
- El JavaScript que se crea al ejecutarse (`eval`, `new Function`, un worker desde un `Blob`) funciona, y lo ejecuta el intérprete. También las funciones con `with` o `eval`, y las de más de 25 000 bytes de bytecode.
- El valor de `Function.prototype.toString()` y las pilas de los errores no cambian.
- iOS y Android compilan el C con el proyecto que genera `w2n package`. macOS y Windows lo compilan en ese momento con CMake, y la primera vez tardan unos minutos. Si no hay compilador, `w2n` avisa y la app usa el intérprete.
- `w2n run` y `w2n compile` no usan código máquina.

**Solo código máquina:** `w2n package --js-aot-only` (o `"jsAotOnly": true` en `w2n.json`) no incluye el compilador de JavaScript en la app ni el texto de los guiones.

- `w2n` se detiene si el JavaScript usa `eval`, `new Function`, `setTimeout` o `setInterval` con texto, o si una página tiene un enlace `javascript:`. Se detiene aunque esa parte nunca se use. La única excepción es el código que QuickJS elimina al compilar, como `if (0) eval(x)`: no existe en la app.
- Lo que no se puede detectar antes, como un `onclick` escrito con `innerHTML`, causa un error al ejecutarse.
- `toString()` de una función devuelve `[native code]`.
- Necesita el motor QuickJS y un compilador.

## w2n.json

```json
{
  "name": "Mi App", "id": "com.ejemplo.miapp", "version": "1.0.0", "main": "index.html",
  "window": { "width": 720, "height": 520 },
  "permissions": ["dialog", "clipboard", "fs.read:~/Documents", "process:git"]
}
```

Permisos: `fs.read`, `fs.write`, `dialog`, `window`, `menu`, `notification`, `clipboard`, `process:<programa>`, `external`, `net`, `midi`, `midi:sysex`, `microphone`, `camera`, `bluetooth`, `usb`, `serial`, `hid`, `geolocation` y `speech`. Lo que no está en la lista se bloquea.

- `"net:https://api.ejemplo.com"` permite un sitio. `"net"` los permite todos. No hay CORS: la lista decide.
- Si el sistema también pide permiso, muestra su propio diálogo. `"permissionText": { "camera": "Para leer códigos QR." }` cambia el texto.
- `w2n package` agrega cada permiso al manifiesto de Android y al `Info.plist`.

- `fs.read` y `fs.write` dan acceso a la carpeta de datos de la app. `fs.read:<ruta>` agrega otra ruta.
- Un archivo que la persona elige en un diálogo queda autorizado.
- Los procesos se ejecutan sin shell. En Windows se rechazan los `.bat` y `.cmd`.
- No se cargan scripts remotos, salvo dentro de un `<iframe>`.

## API nativas

```js
const ruta = await w2n.dialog.open({ extensions: ["txt"] });
const texto = await w2n.fs.readText(ruta);
await w2n.clipboard.write(texto);
await w2n.notify("Listo", "Texto copiado");
const { code, stdout } = await w2n.process.run("git", ["status"]);
w2n.menu.set([{ title: "Archivo", items: [{ title: "Abrir", key: "o", click: abrir }] }]);
w2n.window.open("ajustes.html", { title: "Ajustes", width: 400, height: 300 });
```

También hay `fs.readBytes`, `writeText`, `writeBytes`, `appendText`, `list`, `stat`, `exists`, `mkdir`, `remove`, `rename`, `dataDir`, `dialog.save`, `dialog.folder` y `openExternal`.

## Qué se soporta

**CSS:** bloque, inline, Flexbox, Grid, tablas, `float`, `position` (también `sticky`), `@container`, variables, `calc()`, `color-mix()`, herencia, especificidad, `!important`, `@layer`, anidamiento, `@media`, `prefers-color-scheme`, transiciones, `@keyframes`, transformaciones 2D, imágenes y degradados de fondo, sombras, `text-shadow`, `text-indent`, `filter`, `backdrop-filter`, `mix-blend-mode`, `::selection`, `outline`, `clip-path`, `image-rendering`, `@font-face` y `@import` locales.

**API web:** Canvas 2D, `<svg>`, WebGL 1 y 2, Web Audio (con `AudioWorklet`), Web Workers, WebAssembly, eventos de puntero, táctiles y de rueda, `MutationObserver`, `ResizeObserver` e `IntersectionObserver`.

| Grupo | API |
|---|---|
| Aparatos | Web MIDI (con SysEx), Gamepad, Web Bluetooth, WebUSB, Web Serial, WebHID |
| Captura | `getUserMedia`, `MediaRecorder` (MP4 con AAC y H.264), `MediaStream` en Web Audio y `<video>` |
| Red | `fetch`, `XMLHttpRequest`, `WebSocket`, `EventSource`. El sistema hace el TLS |
| Datos | IndexedDB, Cache, `localStorage` (SQLite), OPFS, selectores de archivos |
| Sistema | `Notification`, `share`, `geolocation`, `wakeLock`, `mediaSession`, `vibrate`, voz a texto y texto a voz |
| Elementos | `<audio>`, `<video>`, `<iframe>`, custom elements, shadow DOM, `popover`, `<dialog>` modal |
| Edición | `contenteditable`, `Selection`, `Range`, `execCommand`, `beforeinput`, `TreeWalker` |

**`contenteditable`** es una vista de texto nativa (`NSTextView`, `UITextView`, `EditText` o `RichEditBox`). El teclado, el dictado y la corrección son los del sistema. Cada cambio se repite en el DOM con las reglas de Chromium.

**`<iframe>`** acepta archivos de la app, `srcdoc` y sitios con permiso `net:`. Un sitio remoto se copia al abrir (hasta 200 archivos), solo puede usar la red hacia su origen y guarda sus datos en una carpeta aparte.

| | Canvas 2D y SVG | WebGL |
|---|---|---|
| macOS, iOS | CoreGraphics y CoreText | OpenGL (CGL) y OpenGL ES (EAGL) |
| Android | `android.graphics.Canvas` | OpenGL ES |
| Windows | Direct2D y DirectWrite | OpenGL (WGL) |

El motor de Web Audio es C++ propio y es igual en todas las plataformas.

**Idioma:** `navigator.language` es el idioma del sistema. Si el sistema no informa uno, es `en-US`.

**Foco:** un clic fuera de un campo de texto le quita el foco, y un clic en un botón le da el foco, como en Chromium. `change` solo ocurre si el texto cambió.

**Botones:** un `<button>` con fondo o borde del autor pierde el aspecto nativo, como en los navegadores. Sin ese CSS es nativo.

**Tamaño de letra:** el texto sin CSS usa el tamaño del sistema (13 en macOS, 17 en iOS). `rem` mide 16 px si el autor no cambia el `font-size` de `html`, como en los navegadores.

**No se soporta:**

- `contentDocument` de un `<iframe>` (es `null`; usa `postMessage`).
- Custom elements con `extends` (`is="…"`).
- Imágenes, campos y otras vistas dentro de un `contenteditable`; un `<span contenteditable>` en línea.
- Mostrar una selección que abarca varios bloques fuera de un editor. `Selection` y `Range` sí la calculan.
- `Element.animate`, `<video poster>` y transferir un `MessagePort`.
- Módulos ES sin compilar con JavaScriptCore. Los proyectos que pasan por esbuild sí funcionan.
- Procesos y menús en iOS; elegir carpetas en Android.
- `word-break: break-all` se trata como `break-word` en macOS, iOS y Android.

**Con diferencias:**

- `text-shadow` con desenfoque en Windows: son copias tenues del texto, no un desenfoque real.
- `filter` y `backdrop-filter` en iOS: el núcleo calcula una imagen cuando cambia la página, no en cada cuadro del sistema.
- `reset()` de WebUSB en Windows solo reinicia los canales.

Un `<table>` es una tabla nativa si solo tiene texto. Con `colspan`, `rowspan` o controles dentro, usa el layout web y muestra un aviso.

## Velocidad

- Un cambio en el DOM recalcula solo los estilos, las cajas y las vistas que dependen de él.
- El `.w2n` guarda los scripts compilados para QuickJS. Al abrir no se analiza su texto. JavaScriptCore y V8 usan el texto.
- Una página sin scripts no crea el motor de JS.

Medido en Linux sin pantalla, con QuickJS, desde abrir el `.w2n` hasta la primera vista:

| Prueba | 1.1 | 1.2 |
|---|---|---|
| HyperDAW | 142 ms | 20 ms |
| Emulador MTV3700 | 54 ms | 26 ms |
| TELAR (web) | 46 ms | 17 ms |
| TELAR 3D | 79 ms | 15 ms |
| Página de 1500 filas que hace 1500 cambios | 1540 ms | 490 ms |
| 20 cambios de texto con medida en esa página | 1079 ms | 31 ms |

La memoria queda casi igual. El emulador MTV3700 usa más (23 a 32 MB) porque su script compilado también se carga.

## Formato .w2n

El archivo se abre con mmap. Contiene la tabla de textos, el DOM plano, las reglas CSS ya analizadas, los estilos iniciales resueltos, los scripts compilados y los recursos. Un archivo de la versión 1.1 se debe compilar otra vez.
Los estilos precalculados se usan solo si coinciden la plataforma, el tamaño de letra y los media queries. Si no, se resuelven desde las reglas.

## Exportar

| Formato | Conserva | Pierde |
|---|---|---|
| `storyboard` | Auto Layout, texto, colores, controles | JS, `:hover`, media queries, degradados |
| `storyboard-runtime` | todo (usa el motor) | nada; necesita la biblioteca de Web2Native |
| `android-xml` | layout, drawables, opciones de `<select>` | JS, `:hover`, estilos mezclados en un texto |
| `xaml` | Grid, texto con formato, degradados | JS, `:hover`, sombras |
| `swiftui` | pilas, cuadrículas, `@State` por campo | JS, `:hover`, columnas `fr` desiguales |

## Pruebas

```sh
./build/w2n_tests                                           # núcleo (Linux)
./build/w2n_incremental 300 7                               # actualización parcial contra completa, con cambios al azar
python3 tests/layout_vs_chromium.py build/w2n 600 7         # layout contra Chromium (Playwright). FLOATS=1 agrega floats
python3 tests/typing_vs_chromium.py build/w2n_typing        # las mismas teclas en un contenteditable
python3 tests/web_vs_chromium.py build/w2n_probe quickjs          # 47 pruebas de API web contra Chromium
python3 tests/scene_vs_chromium.py nombre=captura.png       # escena de dibujo de 16 celdas contra Chromium
```

`w2n_probe` abre la app sin pantalla y con reloj real: `w2n_probe <carpeta> <ms> <motor>`. Los motores `jsc` y `v8` se pueden probar si se compilaron. Las capturas de canvas necesitan `-DW2N_CAIRO=ON`. `tests/devices` se abre con `w2n_probe_sys`, que usa un sistema simulado (`fake_system.h`).

### Estado de cada parte

| Parte | Verificación |
|---|---|
| Núcleo y JS | 188/188 con QuickJS en Linux con cairo |
| Actualización parcial | 4200 cambios al azar: las vistas quedan igual que con una actualización completa |
| API web contra Chromium | QuickJS 46/47 en Linux (no tiene WebAssembly) |
| Datos | IndexedDB, Cache y OPFS: 27/27 iguales a Chromium con QuickJS |
| Red | Antes de unir las versiones: Android 41/44 y Wine 43/44 iguales a Chromium, contra un servidor local y sin TLS. Falta repetirlo |
| Edición | 44/44 secuencias de teclas iguales a Chromium con la vista simulada. Antes de unir las versiones, también con `EditText` de Android y `NSTextView` de GNUstep |
| Aparatos y captura | La parte de JS: 25/25 con un sistema simulado. MIDI, Bluetooth, USB, HID, cámara y micrófono: falta probar con aparatos reales |
| Lector de `.w2n` | 7500 archivos corruptos con ASan y UBSan, sin errores de memoria |
| Layout | 706/707 páginas y 15784/15804 cajas iguales a Chromium 159 (tolerancia de 0.6 px) |
| Texto en macOS e iOS | `w2n_apple_text`: 114/114. Línea base y alto de línea contra la tinta que dibuja TextKit |
| React | Plantilla, `.jsx` desde HTML, dependencias de npm, Tailwind 3 y 4, recarga al guardar y paquete de Android |
| Android | Emulador con Android 14: compila con Gradle, abre y completa los recorridos de `tests/`. Con las apps de prueba (versión anterior) faltaba un botón en una; corregido, falta repetirlo. Falta un dispositivo real |
| macOS | macOS 15 con Xcode 16.4: compila, abre y completa los recorridos |
| iOS | Simulador de iPhone con iOS 18: compila, abre y completa los recorridos. Falta un iPhone real |
| Windows | Windows Server 2022 con Visual Studio y Windows App SDK 1.6: compila, abre y completa los recorridos. WebGL se probó con Mesa, sin GPU |
| Exportadores | Android: enlazado con aapt2 y dibujado. XAML: tipos y atributos revisados. Storyboard: XML y referencias. SwiftUI: sin compilar |

Wine no implementa capas, líneas punteadas ni algunas curvas de Direct2D. Esas partes de Windows no están verificadas.

Diferencias conocidas de layout: Chromium redondea a 1/64 px, y a veces parte una línea que aquí cabe justa. También pueden cambiar el tamaño intrínseco de columnas con `wrap` anidadas, las líneas base con `wrap-reverse` y el texto que no cabe junto a un float dentro de una caja muy estrecha.

## Código

`core/` CSS, layout y motor · `js/` DOM y adaptadores de JS · `backends/` una carpeta por sistema · `cli/` comandos, empaquetado y exportadores · `third_party/` lexbor (Apache 2.0) y QuickJS-ng (MIT) y SQLite (dominio público), cada uno con su licencia. QuickJS tiene un cambio marcado con `Web2Native`: las funciones de un script comparten su texto en memoria.
