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
- El JavaScript que se crea al ejecutarse (`eval`, `new Function`, un worker desde un `Blob`) funciona, y lo ejecuta el intérprete. También las funciones con `with` o `eval`, y las de más de 40 000 bytes de bytecode.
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

Permisos: `fs.read`, `fs.write`, `dialog`, `window`, `menu`, `notification`, `clipboard`, `process:<programa>`, `external`. Lo que no está en la lista se bloquea.

- `fs.read` y `fs.write` dan acceso a la carpeta de datos de la app. `fs.read:<ruta>` agrega otra ruta.
- Un archivo que la persona elige en un diálogo queda autorizado.
- Los procesos se ejecutan sin shell. En Windows se rechazan los `.bat` y `.cmd`.
- No se cargan scripts remotos.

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

**CSS:** bloque, inline, Flexbox, Grid, tablas, `position` (también `sticky`), variables, `calc()`, `color-mix()`, herencia, especificidad, `!important`, `@layer`, anidamiento, `@media`, `prefers-color-scheme`, transiciones, `@keyframes`, transformaciones 2D, imágenes y degradados de fondo, sombras, `outline`, `clip-path`, `image-rendering`, `@font-face` y `@import` locales.

**API web:** Canvas 2D, `<svg>`, WebGL 1 y 2, Web Audio (con `AudioWorklet`), Web Workers, WebAssembly, eventos de puntero, táctiles y de rueda, `MutationObserver`, `ResizeObserver` e `IntersectionObserver`.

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

- `float`, `@container`, `filter`, `backdrop-filter`, `mix-blend-mode`, `text-shadow`, `text-indent` y `::selection`.
- `<video>`, `<audio>`, `<iframe>`, custom elements, IndexedDB y `XMLHttpRequest`.
- `fetch()` a la red y `WebSocket`. `fetch()` solo lee archivos de la app.
- Micrófono, cámara y Web MIDI. `MessagePort` no se puede transferir.
- Módulos ES sin compilar con JavaScriptCore. Los proyectos que pasan por esbuild sí funcionan.
- Procesos y menús en iOS; elegir carpetas en Android.
- En Windows: borde `double` (se dibuja sólido) y `clip-path` que no sea `inset()`.

Un `<table>` es una tabla nativa si solo tiene texto. Con `colspan`, `rowspan` o controles dentro, usa el layout web y muestra un aviso.

## Formato .w2n

El archivo se abre con mmap. Contiene la tabla de textos, el DOM plano, las reglas CSS ya analizadas, los estilos iniciales resueltos y los recursos.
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
./build/w2n_tests                                          # núcleo (Linux)
python3 tests/layout_vs_chromium.py build/w2n 600 7        # layout contra Chromium (Playwright)
python3 tests/web_vs_chromium.py build/w2n_probe quickjs   # 46 pruebas de API web contra Chromium
python3 tests/scene_vs_chromium.py nombre=captura.png      # escena de dibujo de 16 celdas contra Chromium
```

`w2n_probe` abre la app sin pantalla y con reloj real: `w2n_probe <carpeta> <ms> <motor>`. Los motores `jsc` y `v8` se pueden probar si se compilaron. Las capturas de canvas necesitan `-DW2N_CAIRO=ON`.

### Estado de cada parte

| Parte | Verificación |
|---|---|
| Núcleo y JS | 157/157 con QuickJS en Linux; 150/150 sin cairo. Antes, con 116 pruebas: V8 y JSC en Linux con ASan y UBSan |
| API web contra Chromium | QuickJS 45/46 en Linux, macOS, iOS, Android y Windows (no tiene WebAssembly). Antes, con 42 pruebas: JSC 42/42, V8 41/42 (la versión usada no tiene `ArrayBuffer.transfer`) |
| Lector de `.w2n` | 7500 archivos corruptos con ASan y UBSan, sin errores de memoria |
| Layout | 660/660 páginas y 15566/15566 cajas iguales a Chromium 161 (tolerancia de 0.6 px). Prueba al azar más larga: 2457 de 2460 páginas |
| Texto en macOS e iOS | `w2n_apple_text`: 114/114. Línea base y alto de línea contra la tinta que dibuja TextKit |
| React | Plantilla, `.jsx` desde HTML, dependencias de npm, Tailwind 3 y 4, recarga al guardar y paquete de Android |
| Android | Emulador con Android 14: compila con Gradle, abre y completa los recorridos de `tests/`. Con las apps de prueba (versión anterior) faltaba un botón en una; corregido, falta repetirlo. Falta un dispositivo real |
| macOS | macOS 15 con Xcode 16.4: compila, abre y completa los recorridos |
| iOS | Simulador de iPhone con iOS 18: compila, abre y completa los recorridos. Falta un iPhone real |
| Windows | Windows Server 2022 con Visual Studio y Windows App SDK 1.6: compila, abre y completa los recorridos. WebGL se probó con Mesa, sin GPU |
| Exportadores | Android: enlazado con aapt2 y dibujado. XAML: tipos y atributos revisados. Storyboard: XML y referencias. SwiftUI: sin compilar |

Diferencias conocidas de layout: Chromium redondea a 1/64 px, y a veces parte una línea que aquí cabe justa. El ancho intrínseco de columnas con `wrap` anidadas también puede cambiar.

## Código

`core/` CSS, layout y motor · `js/` DOM y adaptadores de JS · `backends/` una carpeta por sistema · `cli/` comandos, empaquetado y exportadores · `third_party/` lexbor (Apache 2.0) y QuickJS-ng (MIT), cada uno con su licencia.
