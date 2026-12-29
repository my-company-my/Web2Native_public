// Web2Native — herramienta de línea de comandos: w2n
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include "../core/app.h"
#include "../core/headless.h"
#include "../core/pack.h"
#include "aot.h"
#include "bundle.h"
#include "export.h"
#include "package.h"
#include "self.h"
using namespace w2n; namespace fs = std::filesystem;

static const char* kHelp = R"(Web2Native 1.1.0 — HTML + CSS + JS con controles nativos

Uso:
  w2n new <carpeta> [--react]                crea un proyecto de ejemplo
  w2n run <carpeta|archivo.html|app.w2n>     abre la app en una ventana nativa
  w2n check <carpeta>                        lista el CSS y HTML no soportado
  w2n compile <carpeta> [-o app.w2n]         genera el binario optimizado
  w2n package <carpeta> [-o salida]          genera la app para --target
  w2n export <carpeta> --to <formato> [-o salida]
      formatos: storyboard           Auto Layout puro, sin motor (avisa de lo que se pierde)
                storyboard-runtime   storyboard con vistas del motor (conserva el CSS)
                android-xml, xaml, swiftui

React, TypeScript y paquetes npm: w2n compila con esbuild cuando la página carga un .jsx, .tsx o .ts,
o cuando "main" de w2n.json es un archivo de ese tipo. Necesita Node.js.

Opciones:
  --target <macos|ios|android|windows>   plataforma (la actual si se omite)
  --js <quickjs|system|jsc|v8>           motor de JS (quickjs si se omite)
  --page <archivo.html>                  página para run y export
  --size <ancho>x<alto>                  tamaño para export y dump
  --js-aot-only                          package: la app no incluye el compilador de JS. No puede usar eval,
                                         new Function ni otro JavaScript creado al ejecutarse
  --yes                                  instala sin preguntar los paquetes npm que faltan
  --dark                                 modo oscuro para export y dump
)";
static bool writeFile(const fs::path& p, const std::string& s) { std::error_code ec; if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec); std::ofstream f(p, std::ios::binary); f << s; f.close(); return bool(f); }
static int fail(const std::string& m) { std::cerr << "w2n: " << m << "\n"; return 1; }
// JSON con la posición de cada elemento. Lo usan las pruebas que comparan con un navegador.
static std::string dump(Engine& e) {
    std::string o = "{"; Document::each(e.doc.root, [&](Node* n) { if (n->isText || !n->has("data-t")) return; Box* b = e.boxOf(n); char s[160]; if (!b) snprintf(s, sizeof s, "null"); else { Rect r; e.absRect(b, r); snprintf(s, sizeof s, "[%.3f,%.3f,%.3f,%.3f]", r.x, r.y, r.w, r.h); } o += (o.size() > 1 ? ",\n" : "") + Json::quote(n->attrOr("data-t")) + ":" + s; }); return o + "}\n";
}
// React dibuja en tareas posteriores a la carga: avanza el reloj hasta 1 s o hasta que no queda trabajo.
static void settle(HeadlessBackend& be, Engine& e) {
    double end = be.clock + 1000; for (int i = 0; i < 2000 && be.clock < end; i++) { if (be.woken) { be.woken = false; e.onWake(); e.flush(); continue; } if (be.frame) { be.frame = false; be.clock += 16; e.onFrame(be.clock); e.flush(); continue; } if (be.timers.empty()) break; auto it = std::min_element(be.timers.begin(), be.timers.end()); auto t = *it; if (t.first >= end) break; be.timers.erase(it); be.clock = std::max(be.clock, t.first); e.onTimer(t.second); e.flush(); }
}
int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    std::vector<std::string> pos; std::map<std::string, std::string> opt; static const char* withVal[] = {"-o", "--target", "--js", "--page", "--size", "--to"};
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; if (a.rfind("-psn_", 0) == 0) continue; bool v = std::find_if(std::begin(withVal), std::end(withVal), [&](const char* w) { return a == w; }) != std::end(withVal); if (v) { if (i + 1 >= argc) return fail("falta el valor de " + a); opt[a] = argv[++i]; } else if (a[0] == '-') { if (a != "--dark" && a != "--react" && a != "--js-aot-only" && a != "--yes" && a != "-h" && a != "--help" && a != "--version") return fail("opción desconocida: " + a); opt[a] = "1"; } else pos.push_back(a); }
    if (opt.count("--version")) { std::cout << "Web2Native 1.1.0 (JS: " << jsEnginesAvailable() << ")\n"; return 0; }
    // Dentro de una app empaquetada no hay argumentos: abre el .w2n incluido.
    if (pos.empty() && !opt.count("-h") && !opt.count("--help")) { std::string c = ownPack(), err; if (!c.empty()) { AppConfig cfg; if (!openApp(c, "", cfg, err)) return fail(err);
#ifdef W2N_HAS_UI
        return runNativeApp(cfg);
#endif
        } }
    if (pos.empty() || opt.count("-h") || opt.count("--help")) { std::cout << kHelp; return pos.empty() && !opt.count("-h") && !opt.count("--help"); }
    std::string cmd = pos[0]; if (pos.size() < 2) return fail("falta la carpeta de la app. Usa: w2n --help"); std::string path = pos[1], err; Platform plat =
#if defined(__APPLE__)
        Platform::MacOS;
#elif defined(_WIN32)
        Platform::Windows;
#else
        Platform::Headless;
#endif
    if (opt.count("--target")) { auto& t = opt["--target"]; if (t == "macos") plat = Platform::MacOS; else if (t == "ios") plat = Platform::IOS; else if (t == "android") plat = Platform::Android; else if (t == "windows") plat = Platform::Windows; else return fail("plataforma desconocida: " + t); }
    if (cmd == "new") return newProject(path, opt.count("--react"), err) ? (std::cout << "Proyecto creado en " << path << "\nPruébalo con: w2n run " << path << "\n", 0) : fail(err);
    AppConfig cfg; if (!openApp(path, opt.count("--js") ? opt["--js"] : "", cfg, err)) return fail(err); if (opt.count("--page")) cfg.page = opt["--page"];
    if (!makeJsEngine(cfg.manifest.js, [](auto&, auto&) { return JsVal(); }, [](auto&, auto&) { return false; }) && (cmd == "run" || cmd == "dump")) return fail("motor de JS no disponible: " + cfg.manifest.js + " (disponibles: " + jsEnginesAvailable() + ")");
    Bundle bun; std::string root = fs::is_directory(path) ? path : cfg.dev ? fs::absolute(path).parent_path().string() : ""; bool built = false; if (cfg.dev && Bundle::needed(root, cfg)) { bun.root = root; bun.yes = opt.count("--yes"); bun.prod = cmd == "compile" || cmd == "package" || cmd == "export"; if (!bun.build(cfg, err)) return fail(err); built = true; std::cerr << "esbuild: " << bun.size << "\n"; }
    if (cmd == "run") {
#ifdef W2N_HAS_UI
        if (cfg.dev) { auto again = [&bun, cfg, page = opt.count("--page") ? opt["--page"] : cfg.manifest.main, built]() mutable { if (!built) return true; Bundle b = bun; b.yes = false; AppConfig c = cfg; std::string e; std::string j = [&] { std::ifstream f(fs::path(b.root) / "w2n.json"); return std::string((std::istreambuf_iterator<char>(f)), {}); }(); Manifest m; std::string x; if (!j.empty() && m.parse(j, x)) c.page = m.main; if (b.build(c, e)) return true; std::cerr << "w2n: " << e << "\n"; return false; }; cfg.res = watchDir(cfg.res, root, again); }
        return runNativeApp(cfg);
#else
        return fail("esta compilación no tiene interfaz nativa. Compila w2n en macOS o Windows");
#endif
    }
    Env env = platformEnv(plat); env.dark = opt.count("--dark"); if (opt.count("--size")) { if (sscanf(opt["--size"].c_str(), "%fx%f", &env.width, &env.height) != 2) return fail("--size debe ser <ancho>x<alto>"); }
    if (cmd == "dump" || cmd == "check" || cmd == "export") {
        HeadlessBackend be(env); be.quiet = be.approx = cmd != "dump"; Engine e(be, cfg.res, cfg.manifest); e.runScripts = cmd == "dump" || built; e.load(cfg.page); e.flush(); if (e.runScripts) settle(be, e); if (cmd == "dump") { std::cout << dump(e); return 0; }
        if (cmd == "check") { std::set<std::string> all(e.warnings().begin(), e.warnings().end()); for (auto& p : fs::recursive_directory_iterator(fs::is_directory(path) ? fs::path(path) : fs::path(path).parent_path())) if (p.path().extension() == ".html" && fs::is_directory(path)) { e.load(fs::relative(p.path(), path).generic_string()); e.flush(); all.insert(e.warnings().begin(), e.warnings().end()); } for (auto& w : all) std::cout << "• " << w << "\n"; std::cout << (all.empty() ? "Sin avisos.\n" : std::to_string(all.size()) + " avisos.\n"); return 0; }
        ExportResult r = exportPage(e, opt["--to"], cfg.manifest); if (!r.error.empty()) return fail(r.error); fs::path out = opt.count("-o") ? fs::path(opt["-o"]) : fs::path(r.defaultName); if (!writeFile(out, r.text)) return fail("no se pudo escribir " + out.string()); for (auto& f : r.extra) if (!writeFile(out.parent_path() / f.first, f.second)) return fail("no se pudo escribir " + f.first);
        for (auto& w : r.lost) std::cerr << "aviso: " << w << "\n"; std::cout << out.string() << (r.lost.empty() ? "" : " (" + std::to_string(r.lost.size()) + " avisos)") << "\n"; return 0;
    }
    if (cmd == "compile" || cmd == "package") {
        if (!fs::is_directory(path)) return fail("se necesita la carpeta de la app, no un archivo"); if (plat == Platform::Headless) return fail("indica --target macos, ios, android o windows");
        if (opt.count("--js")) cfg.manifest.js = opt["--js"]; bool ok; std::string mj = cfg.res->text("w2n.json", &ok); if (!ok) mj = "{\"name\":\"" + cfg.manifest.name + "\"}"; auto setKey = [&](const char* key, const std::string& val) { size_t c = mj.rfind('}'); size_t k = mj.find(std::string("\"") + key + "\""); if (k == std::string::npos) mj = mj.substr(0, c) + (mj.find(':') == std::string::npos ? "" : ",") + "\"" + key + "\":" + Json::quote(val) + "}"; else { size_t q = mj.find('"', mj.find(':', k)), z = mj.find('"', q + 1); mj = mj.substr(0, q) + Json::quote(val) + mj.substr(z + 1); } }; if (opt.count("--js")) setKey("js", opt["--js"]); if (built) setKey("main", cfg.manifest.main);
        env.width = cfg.manifest.width; env.height = cfg.manifest.height; if (env.touch) { Env d = platformEnv(plat); env.width = d.width; env.height = d.height; } std::set<std::string> skip{"package.json", "package-lock.json", "tsconfig.json", "tailwind.config.js"}; if (!built) skip.clear(); for (auto& i : bun.inputs) skip.insert(i); std::string bin; Pack::Stats st; std::vector<std::string> warns; std::unique_ptr<AotCompiler> aot; bool only = opt.count("--js-aot-only") || cfg.manifest.jsAotOnly;
        if (only && cmd == "compile") { if (opt.count("--js-aot-only")) return fail("--js-aot-only solo funciona con w2n package: un .w2n no contiene código máquina"); only = false; } if (only && cfg.manifest.js != "quickjs") return fail("--js-aot-only necesita el motor quickjs"); if (cmd == "package" && cfg.manifest.js == "quickjs") aot = std::make_unique<AotCompiler>(only);
        if (!Pack::build(built ? bun.dirs : std::vector<std::string>{path}, skip, cfg.manifest, mj, env, bin, st, warns, err, aot.get())) return fail(err); if (aot && !aot->finish(err)) return fail(err); if (aot) warns.insert(warns.end(), aot->warnings.begin(), aot->warnings.end()); for (auto& w : warns) std::cerr << "aviso: " << w << "\n";
        std::cout << st.pages << " páginas, " << st.nodes << " nodos, " << st.styles << " estilos, " << st.rules << " reglas (" << st.dropped << " sin uso eliminadas), " << st.assets << " recursos, " << st.bytes << " bytes\n"; if (aot) std::cout << "JavaScript: " << aot->scripts() << " guiones, " << aot->native << " de " << aot->functions << " funciones en código máquina\n";
        if (cmd == "compile") { fs::path out = opt.count("-o") ? fs::path(opt["-o"]) : fs::path("app.w2n"); if (!writeFile(out, bin)) return fail("no se pudo escribir " + out.string()); std::cout << out.string() << "\n"; return 0; }
        std::string where; if (!packageApp(plat, cfg.manifest, bin, opt.count("-o") ? opt["-o"] : "dist", selfPath(), where, err, aot.get())) return fail(err); std::cout << where << "\n"; return 0;
    }
    return fail("comando desconocido: " + cmd + ". Usa: w2n --help");
}
