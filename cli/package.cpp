// Web2Native — creación de proyectos y empaquetado.
#include "package.h"
#include "aot.h"
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <map>
#ifndef W2N_SOURCE_DIR
#define W2N_SOURCE_DIR ""
#endif
namespace w2n {
// La CLI es un programa de consola. En la app empaquetada se cambia el subsistema del PE a GUI para que no abra una consola.
static bool guiSubsystem(const std::filesystem::path& p) {
    std::fstream f(p, std::ios::binary | std::ios::in | std::ios::out); uint32_t pe = 0; char sig[4] = {}; f.seekg(0x3C); f.read((char*)&pe, 4); f.seekg(pe); f.read(sig, 4); if (!f || memcmp(sig, "PE\0\0", 4)) return false; uint16_t gui = 2; f.seekp(pe + 24 + 68); f.write((char*)&gui, 2); return bool(f);
}
namespace fs = std::filesystem;
static bool put(const fs::path& p, const std::string& s, std::string& err) { std::error_code ec; fs::create_directories(p.parent_path(), ec); std::ofstream f(p, std::ios::binary); f << s; f.close(); if (!f) err = "no se pudo escribir " + p.string(); return bool(f); }
static std::string xml(const std::string& s) { std::string o; for (char c : s) o += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '"' ? "&quot;" : std::string(1, c); return o; }
static std::string safe(const std::string& s) { std::string r; for (char c : s) if (isalnum((unsigned char)c) || c == '-' || c == '_' || (unsigned char)c >= 128) r += c; return r.empty() ? "App" : r; }
static fs::path home() { if (const char* h = getenv("W2N_HOME")) return h; return W2N_SOURCE_DIR; }
// CMake sustituye ${...} al copiar este Info.plist (y lo dejaría vacío); $(...) llega intacto a Xcode, que pone el nombre del ejecutable.
static bool plainNet(const Manifest& m) { for (auto& p : m.permissions) if (p == "net" || p.rfind("net:http://", 0) == 0 || p.rfind("net:ws://", 0) == 0) return true; return false; }  // la página puede usar conexiones sin cifrar
// Texto que el sistema muestra al pedir cada permiso. w2n.json lo cambia con "permissionText".
static std::string whyText(const Manifest& m, const std::string& p) { auto i = m.permissionText.find(p); if (i != m.permissionText.end()) return i->second; static const std::map<std::string, std::string> d = {{"microphone", "usa el micrófono para grabar o analizar sonido."}, {"camera", "usa la cámara para mostrar o grabar video."}, {"bluetooth", "se conecta a dispositivos Bluetooth."}, {"geolocation", "usa tu ubicación."}, {"speech", "convierte tu voz en texto."}, {"net", "se conecta a dispositivos de tu red local."}}; return m.name + " " + d.at(p); }
static std::string plist(const Manifest& m, bool ios) {
    std::string k = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\">\n<dict>\n"; auto kv = [&](const char* a, const std::string& b) { k += std::string("\t<key>") + a + "</key>\n\t<string>" + xml(b) + "</string>\n"; };
    kv("CFBundleName", m.name); kv("CFBundleDisplayName", m.name); kv("CFBundleIdentifier", m.id); kv("CFBundleVersion", m.version); kv("CFBundleShortVersionString", m.version); kv("CFBundleExecutable", ios ? "$(EXECUTABLE_NAME)" : safe(m.name)); kv("CFBundlePackageType", "APPL"); kv("CFBundleInfoDictionaryVersion", "6.0");
    if (m.allows("microphone") || m.allows("speech")) kv("NSMicrophoneUsageDescription", whyText(m, m.allows("microphone") ? "microphone" : "speech")); if (m.allows("speech")) kv("NSSpeechRecognitionUsageDescription", whyText(m, "speech")); if (m.allows("camera")) kv("NSCameraUsageDescription", whyText(m, "camera")); if (m.allows("bluetooth")) kv("NSBluetoothAlwaysUsageDescription", whyText(m, "bluetooth")); if (m.allows("geolocation")) { kv("NSLocationWhenInUseUsageDescription", whyText(m, "geolocation")); if (!ios) kv("NSLocationUsageDescription", whyText(m, "geolocation")); }
    if (plainNet(m)) { kv("NSLocalNetworkUsageDescription", whyText(m, "net")); k += "\t<key>NSAppTransportSecurity</key>\n\t<dict><key>NSAllowsArbitraryLoads</key><true/></dict>\n"; }
    if (ios) k += "\t<key>LSRequiresIPhoneOS</key>\n\t<true/>\n\t<key>UILaunchScreen</key>\n\t<dict/>\n\t<key>UISupportedInterfaceOrientations</key>\n\t<array><string>UIInterfaceOrientationPortrait</string><string>UIInterfaceOrientationLandscapeLeft</string><string>UIInterfaceOrientationLandscapeRight</string><string>UIInterfaceOrientationPortraitUpsideDown</string></array>\n"; else { kv("LSMinimumSystemVersion", "14.0"); kv("NSPrincipalClass", "NSApplication"); k += "\t<key>NSHighResolutionCapable</key>\n\t<true/>\n"; } return k + "</dict>\n</plist>\n";
}
static std::string androidPermissions(const Manifest& m) {
    std::string r; auto use = [&](const char* n, const char* extra = "") { std::string l = std::string("    <uses-permission android:name=\"android.permission.") + n + "\"" + extra + " />\n"; if (r.find(l) == std::string::npos) r += l; }; auto feature = [&](const char* n) { std::string l = std::string("    <uses-feature android:name=\"") + n + "\" android:required=\"false\" />\n"; if (r.find(l) == std::string::npos) r += l; };
    use("VIBRATE"); if (m.allows("notification")) use("POST_NOTIFICATIONS"); if (m.allows("net")) { use("INTERNET"); use("ACCESS_NETWORK_STATE"); } if (m.allows("microphone")) { use("RECORD_AUDIO"); use("MODIFY_AUDIO_SETTINGS"); feature("android.hardware.microphone"); } if (m.allows("speech")) use("RECORD_AUDIO"); if (m.allows("camera")) { use("CAMERA"); feature("android.hardware.camera.any"); }
    if (m.allows("bluetooth")) { use("BLUETOOTH_SCAN", " android:usesPermissionFlags=\"neverForLocation\""); use("BLUETOOTH_CONNECT"); use("BLUETOOTH", " android:maxSdkVersion=\"30\""); use("BLUETOOTH_ADMIN", " android:maxSdkVersion=\"30\""); if (!m.allows("geolocation")) use("ACCESS_FINE_LOCATION", " android:maxSdkVersion=\"30\""); feature("android.hardware.bluetooth_le"); }
    if (m.allows("geolocation")) { use("ACCESS_COARSE_LOCATION"); use("ACCESS_FINE_LOCATION"); feature("android.hardware.location"); } if (m.allows("usb") || m.allows("serial") || m.allows("hid")) feature("android.hardware.usb.host"); if (m.allows("midi")) feature("android.software.midi");
    r += "    <queries>\n        <intent><action android:name=\"android.intent.action.TTS_SERVICE\" /></intent>\n"; if (m.allows("speech")) r += "        <intent><action android:name=\"android.speech.RecognitionService\" /></intent>\n"; return r + "    </queries>\n";
}
bool newProject(const std::string& dir, bool react, std::string& err) {
    std::error_code ec; if (fs::exists(fs::path(dir) / "w2n.json", ec)) { err = "ya existe un proyecto en " + dir; return false; } std::string n = safe(fs::absolute(dir).filename().string()), id; for (char c : n) if (isalnum((unsigned char)c)) id += (char)tolower(c); if (id.empty()) id = "app";
    if (react) return put(fs::path(dir) / "w2n.json", "{\n  \"name\": \"" + n + "\",\n  \"id\": \"com.example." + id + "\",\n  \"version\": \"1.0.0\",\n  \"main\": \"App.jsx\",\n  \"window\": { \"width\": 720, \"height\": 520 }\n}\n", err) &&
        put(fs::path(dir) / "App.jsx", "import { useState } from \"react\";\nimport \"./style.css\";\n\n// w2n monta en la ventana el componente que se exporta por defecto.\nexport default function App() {\n  const [n, setN] = useState(0);\n  const [oscuro, setOscuro] = useState(false);\n  return (\n    <main>\n      <h1>Hola desde React</h1>\n      <p>Este botón es del sistema. No tiene CSS.</p>\n      <button onClick={() => setN(n + 1)}>Pulsado {n} veces</button>\n      <label>\n        <input type=\"checkbox\" checked={oscuro} onChange={(e) => setOscuro(e.target.checked)} /> Casilla nativa: {oscuro ? \"sí\" : \"no\"}\n      </label>\n    </main>\n  );\n}\n", err) &&
        put(fs::path(dir) / "style.css", "main { display: flex; flex-direction: column; align-items: flex-start; gap: 12px; }\n", err);
    return put(fs::path(dir) / "w2n.json", "{\n  \"name\": \"" + n + "\",\n  \"id\": \"com.example." + id + "\",\n  \"version\": \"1.0.0\",\n  \"main\": \"index.html\",\n  \"window\": { \"width\": 720, \"height\": 520 },\n  \"permissions\": [\"dialog\", \"notification\"]\n}\n", err) &&
        put(fs::path(dir) / "index.html", "<!doctype html>\n<html lang=\"es\">\n<head>\n  <meta charset=\"utf-8\">\n  <title>" + n + "</title>\n  <link rel=\"stylesheet\" href=\"style.css\">\n</head>\n<body>\n  <h1>Hola</h1>\n  <p>Este botón es del sistema. No tiene CSS.</p>\n  <button id=\"contar\">Pulsado 0 veces</button>\n  <script src=\"app.js\"></script>\n</body>\n</html>\n", err) &&
        put(fs::path(dir) / "style.css", "/* Sin reglas, la página usa el estilo del sistema. */\n", err) && put(fs::path(dir) / "app.js", "// El DOM funciona como en un navegador.\nlet n = 0;\nconst boton = document.getElementById(\"contar\");\nboton.addEventListener(\"click\", () => { boton.textContent = `Pulsado ${++n} veces`; });\n", err);
}
static bool copyTemplate(const fs::path& from, const fs::path& to, const std::vector<std::pair<std::string, std::string>>& vars, std::string& err) {
    std::error_code ec; if (!fs::is_directory(from, ec)) { err = "no se encontró la plantilla " + from.string() + ". Define W2N_HOME con la carpeta del código fuente de Web2Native"; return false; }
    for (auto& e : fs::recursive_directory_iterator(from, ec)) { if (!e.is_regular_file()) continue; std::ifstream f(e.path(), std::ios::binary); std::string s((std::istreambuf_iterator<char>(f)), {}); for (auto& v : vars) for (size_t p = 0; (p = s.find(v.first, p)) != std::string::npos; p += v.second.size()) s.replace(p, v.first.size(), v.second); if (!put(to / fs::relative(e.path(), from), s, err)) return false; } return true;
}
static std::string quote(const std::string& s) {
#ifdef _WIN32
    return "\"" + s + "\"";
#else
    std::string q = "'"; for (char c : s) q += c == '\'' ? std::string("'\\''") : std::string(1, c); return q + "'";
#endif
}
static int run(const std::string& cmd) {
#ifdef _WIN32
    return system(("\"" + cmd + "\"").c_str());  // cmd /c quita las comillas de los extremos
#else
    return system(cmd.c_str());
#endif
}
// macOS y Windows: compila un ejecutable con el JavaScript de la app. La carpeta de compilación se conserva: la segunda vez solo se compila la app.
static fs::path nativeRuntime(const AotCompiler& aot, bool only, std::string& err) {
    std::error_code ec; fs::path src = fs::absolute(home(), ec), b = src / "build" / (only ? "app-aot-only" : "app-aot"), log = b / "w2n.log"; if (home().empty() || !fs::exists(src / "CMakeLists.txt", ec)) { err = "no encuentro el código de Web2Native. Indica su carpeta con la variable W2N_HOME"; return {}; }
    fs::create_directories(b, ec); if (!aot.write((b / "aot").string(), err)) return {}; std::cerr << "Compilando el JavaScript a código máquina (la primera vez tarda unos minutos)…\n"; unsigned j = std::max(1u, std::thread::hardware_concurrency());
    std::string to = " > " + quote(log.string()) + " 2>&1", c1 = "cmake -S " + quote(src.string()) + " -B " + quote(b.string()) + " -DCMAKE_BUILD_TYPE=Release -DW2N_AOT_DIR=" + quote((b / "aot").generic_string()) + to, c2 = "cmake --build " + quote(b.string()) + " --config Release --target w2n --parallel " + std::to_string(j) + to;
    if (run(c1) || run(c2)) { err = "no se pudo compilar (hace falta CMake y un compilador de C++). Detalles: " + log.string(); return {}; }
#ifdef _WIN32
    const char* exe = "w2n.exe";
#else
    const char* exe = "w2n";
#endif
    for (fs::path r : {b / "Release" / exe, b / exe}) if (fs::exists(r, ec)) return r; err = "la compilación no creó " + std::string(exe); return {};
}
bool packageApp(Platform p, const Manifest& m, const std::string& pack, const std::string& out, const std::string& self, std::string& where, std::string& err, const AotCompiler* aot) {
    bool only = aot && aot->exclusive(); auto desktop = [&](bool same, fs::path& rt) {  // false: error
        if (!aot) return true; std::string e = "solo se puede compilar en la misma plataforma"; fs::path r = same ? nativeRuntime(*aot, only, e) : fs::path(); if (!r.empty()) { rt = r; return true; } if (only) { err = "--js-aot-only: " + e; return false; } std::cerr << "aviso: el JavaScript no va en código máquina: " << e << "\n"; return true; };
    bool apple = p == Platform::MacOS || p == Platform::IOS; if ((m.js == "jsc" && !apple) || (m.js == "v8" && apple)) { err = m.js == "jsc" ? "JavaScriptCore solo existe en macOS e iOS; usa --js system o v8" : "V8 no se usa en macOS ni iOS; usa --js system o jsc"; return false; }
    std::error_code ec; std::string n = safe(m.name); auto runtime = [&](const char* os, const char* file, bool same) -> fs::path { if (same) return self; for (fs::path base : {fs::path(self).parent_path(), home()}) { fs::path r = base / "runtimes" / os / file; if (fs::exists(r, ec)) return r; } return {}; };
    if (p == Platform::MacOS) {
#ifdef __APPLE__
        bool same = true;
#else
        bool same = false;
#endif
        fs::path rt = runtime("macos", "w2n", same); if (rt.empty()) { err = "falta el ejecutable de macOS. Compila w2n en un Mac o copia su ejecutable en runtimes/macos/w2n, junto a este programa"; return false; } if (!desktop(same, rt)) return false; fs::path app = fs::path(out) / (n + ".app"); fs::remove_all(app, ec); if (!put(app / "Contents/Info.plist", plist(m, false), err) || !put(app / "Contents/Resources/app.w2n", pack, err)) return false; fs::create_directories(app / "Contents/MacOS", ec); fs::copy_file(rt, app / "Contents/MacOS" / n, fs::copy_options::overwrite_existing, ec); if (ec) { err = "no se pudo copiar el ejecutable: " + ec.message(); return false; }
#ifdef __APPLE__
        std::string q; for (char c : app.string()) q += c == '\'' ? std::string("'\\''") : std::string(1, c); if (system(("codesign --force --sign - '" + q + "' 2>/dev/null").c_str())) { err = "codesign falló"; return false; }
#endif
        where = app.string(); return true;
    }
    if (p == Platform::Windows) {
#ifdef _WIN32
        bool same = true;
#else
        bool same = false;
#endif
        fs::path rt = runtime("windows", "w2n.exe", same); if (rt.empty()) { err = "falta el ejecutable de Windows. Compila w2n en Windows o copia su carpeta en runtimes/windows, junto a este programa"; return false; } if (!desktop(same, rt)) return false; fs::path d = fs::path(out) / n; if (!put(d / "app.w2n", pack, err)) return false;
        for (auto& e : fs::directory_iterator(rt.parent_path(), ec)) { std::string x = lower(e.path().extension().string()); if (e.path() == rt) fs::copy_file(rt, d / (n + ".exe"), fs::copy_options::overwrite_existing, ec); else if (x == ".dll" || x == ".pri" || x == ".winmd") fs::copy_file(e.path(), d / e.path().filename(), fs::copy_options::overwrite_existing, ec); } if (ec) { err = "no se pudo copiar: " + ec.message(); return false; } if (!guiSubsystem(d / (n + ".exe"))) { err = "el ejecutable de Windows no es válido"; return false; } where = d.string(); return true;
    }
    fs::path src = home(); if (!fs::exists(src / "backends/android/template", ec)) { err = "no encuentro el código de Web2Native (hace falta para compilar iOS y Android). Indica su carpeta con la variable W2N_HOME"; return false; } std::string root = fs::absolute(src).generic_string(); std::vector<std::pair<std::string, std::string>> v = {{"@W2N_ROOT@", root}, {"@NAME@", xml(m.name)}, {"@TARGET@", n}, {"@ID@", m.id}, {"@VERSION@", m.version}, {"@PERMISSIONS@\n", androidPermissions(m)}, {"@CLEARTEXT@", plainNet(m) ? "true" : "false"}, {"@JS_SYSTEM@", m.js == "quickjs" ? "OFF" : "ON"}}; fs::path d = fs::path(out) / (n + (p == Platform::IOS ? "-ios" : "-android"));
    std::string gen = aot ? fs::absolute(d / "aot").generic_string() : ""; v.push_back({"@AOT_DIR@", gen}); v.push_back({"@AOT_ARG@", aot ? ", \"-DW2N_AOT_DIR=" + gen + "\"" : ""}); if (aot && !aot->write(gen, err)) return false;
    if (!copyTemplate(src / (p == Platform::IOS ? "backends/apple/ios_template" : "backends/android/template"), d, v, err)) return false; if (p == Platform::IOS) { if (!put(d / "Info.plist", plist(m, true), err) || !put(d / "app.w2n", pack, err)) return false; } else if (!put(d / "app/src/main/assets/app.w2n", pack, err)) return false; where = d.string(); return true;
}
}  // namespace w2n
