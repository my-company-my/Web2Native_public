// Web2Native — integración con esbuild. El trabajo lo hace bundle.mjs dentro de Node; aquí se piden los paquetes que faltan y se vigilan los cambios.
#include "bundle.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <thread>
#include "../core/json.h"
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#define W2N_TTY _isatty(_fileno(stdin))
#define popen _popen
#define pclose _pclose
#else
#include <unistd.h>
#define W2N_TTY isatty(0)
#endif
namespace w2n {
extern const char* const kBundleMjs; extern const size_t kBundleMjsLen;
namespace fs = std::filesystem;
static fs::path P(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); } static std::string S(const fs::path& p) { auto s = p.generic_u8string(); return std::string(s.begin(), s.end()); }
static std::string slurp(const fs::path& p) { std::ifstream f(p, std::ios::binary); return std::string((std::istreambuf_iterator<char>(f)), {}); }
static std::string ext(const std::string& f) { size_t d = f.rfind('.'); return d == std::string::npos ? "" : lower(f.substr(d + 1)); }
static bool code(const std::string& f) { std::string e = ext(f); return e == "jsx" || e == "tsx" || e == "ts" || e == "mts" || e == "js" || e == "mjs"; }
static bool hidden(const fs::path& p) { std::string n = S(p.filename()); return n[0] == '.' || n == "node_modules" || n == "dist" || n == "build" || n == "out"; }
#ifdef _WIN32
static std::string quote(const std::string& a) { std::string r = "\""; int b = 0; for (char c : a) { if (c == '\\') { b++; r += c; continue; } if (c == '"') { r.append(b + 1, '\\'); } b = 0; r += c; } r.append(b, '\\'); return r + "\""; }
static std::string wrap(const std::string& c) { return "\"" + c + "\""; }  // cmd quita el primer y el último par de comillas
#else
static std::string quote(const std::string& a) { std::string r = "'"; for (char c : a) if (c == '\'') r += "'\\''"; else r += c; return r + "'"; }
static std::string wrap(const std::string& c) { return c; }
#endif
bool Bundle::needed(const std::string& root, const AppConfig& c) {
    std::error_code ec; if (!fs::is_directory(P(root), ec)) return false; if (code(c.page)) return true; std::string pj = slurp(P(root) / "package.json"); Json j; bool npm = Json::parse(pj, j) && (!j["dependencies"].o.empty() || !j["devDependencies"].o.empty()); if (j["dependencies"].o.count("tailwindcss") || j["devDependencies"].o.count("tailwindcss")) return true;
    for (auto it = fs::recursive_directory_iterator(P(root), ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (hidden(it->path())) { if (it->is_directory(ec)) it.disable_recursion_pending(); continue; } std::string e = ext(S(it->path())); if (e != "html" && e != "htm") continue; std::string t = lower(slurp(it->path()));
        for (size_t p = 0; (p = t.find("<script", p)) != std::string::npos; p += 7) { size_t q = t.find('>', p); if (q == std::string::npos) break; std::string tag = t.substr(p, q - p); size_t s = tag.find("src"); bool mod = tag.find("module") != std::string::npos; if (tag.find("babel") != std::string::npos || tag.find("text/jsx") != std::string::npos) return true; if (s != std::string::npos) { if (tag.find(".jsx", s) != std::string::npos || tag.find(".tsx", s) != std::string::npos || tag.find(".ts\"", s) != std::string::npos || tag.find(".ts'", s) != std::string::npos || (mod && npm)) return true; } else if (mod) { size_t z = t.find("</script", q); std::string b = t.substr(q, z == std::string::npos ? 0 : z - q); for (const char* k : {"from", "import"}) for (size_t i = 0; (i = b.find(k, i)) != std::string::npos; i++) { size_t c2 = b.find_first_not_of(" \t", i + strlen(k)); if (c2 != std::string::npos && (b[c2] == '"' || b[c2] == '\'') && c2 + 1 < b.size() && b[c2 + 1] != '.' && b[c2 + 1] != '/') return true; } } } } return false;
}
static bool ask(const std::string& q, bool yes) { if (yes) return true; if (!W2N_TTY) return false; std::cerr << q << " [S/n] " << std::flush; std::string a; if (!std::getline(std::cin, a)) return false; a = lower(a); return a.empty() || a[0] == 's' || a[0] == 'y'; }
bool Bundle::build(AppConfig& cfg, std::string& err) {
    std::error_code ec; root = S(fs::weakly_canonical(P(root), ec)); fs::path tmp = P(root) / ".w2n"; out = S(tmp / "app"); fs::create_directories(tmp, ec); { std::ofstream f(tmp / "bundle.mjs", std::ios::binary); f.write(kBundleMjs, (std::streamsize)kBundleMjsLen); if (!f) { err = "no se pudo escribir en " + S(tmp); return false; } } { std::ofstream f(tmp / ".gitignore"); f << "*\n"; }
    Json man; Json::parse(slurp(P(root) / "w2n.json"), man); std::string page = cfg.page;
    for (int round = 0;; round++) {
        std::string arg = "{\"root\":" + Json::quote(root) + ",\"out\":" + Json::quote(out) + ",\"main\":" + Json::quote(page) + ",\"title\":" + Json::quote(cfg.manifest.title.empty() ? cfg.manifest.name : cfg.manifest.title) + ",\"prod\":" + (prod ? "true" : "false") + ",\"tailwind\":" + (man["tailwind"].boolean() ? "true" : "false") + ",\"color\":false}";
        FILE* p = popen(wrap("node " + quote(S(tmp / "bundle.mjs")) + " " + quote(arg)).c_str(), "r"); if (!p) { err = "no se pudo ejecutar node"; return false; } std::string o; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, p)) > 0) o.append(b, n); pclose(p); size_t nl = o.find_last_not_of("\r\n"); o = nl == std::string::npos ? "" : o.substr(0, nl + 1); size_t ln = o.rfind('\n'); Json r; if (!Json::parse(ln == std::string::npos ? o : o.substr(ln + 1), r)) { err = "este proyecto usa JSX, TypeScript o módulos npm, y para compilarlo se necesita Node.js 18 o posterior (https://nodejs.org)" + (o.empty() ? "" : "\n" + o); return false; }
        for (auto& w : r["warnings"].a) std::cerr << w.str(); if (r["ok"].boolean()) { inputs.clear(); for (auto& i : r["inputs"].a) inputs.push_back(i.str()); dirs = {out, root}; if (fs::is_directory(P(root) / "public", ec) && fs::exists(P(root) / "package.json", ec)) dirs.insert(dirs.begin() + 1, S(P(root) / "public")); cfg.res = openDirs(dirs); cfg.page = cfg.manifest.main = r["main"].str(page); char k[40]; snprintf(k, sizeof k, "%.0f KB", r["bytes"].num() / 1024); size = k; return true; }
        std::vector<std::string> miss, decl; for (auto& m : r["missing"].a) miss.push_back(m.str()); for (auto& m : r["declared"].a) decl.push_back(m.str()); if (miss.empty() && decl.empty()) { err = "la compilación falló"; for (auto& e : r["errors"].a) err += "\n" + e.str(); return false; }
        std::string list, cmd = "npm install --no-audit --no-fund --prefix " + quote(root), extra; for (auto& m : decl) list += " " + m; for (auto& m : miss) { list += " " + m; extra += " " + quote(m); } if (round >= 3) { err = "npm no pudo instalar:" + list; return false; }
        if (!ask("Faltan paquetes de npm:" + list + "\n¿Instalarlos ahora en " + root + "?", yes)) { err = "faltan paquetes de npm:" + list + "\nInstálalos con: " + (decl.empty() ? "" : cmd + (extra.empty() ? "" : " && ")) + (extra.empty() ? "" : cmd + extra) + "\no usa la opción --yes"; return false; }
        if (!fs::exists(P(root) / "package.json", ec)) { std::ofstream f(P(root) / "package.json"); f << "{\n  \"private\": true\n}\n"; }  // sin este archivo, npm instala en una carpeta superior
        if (!decl.empty() && std::system(wrap(cmd + " 1>&2").c_str())) { err = "npm install falló"; return false; } if (!extra.empty() && std::system(wrap(cmd + extra + " 1>&2").c_str())) { err = "npm install falló"; return false; }
    }
}
struct Dirs : Resources { std::vector<std::shared_ptr<Resources>> d; bool read(const std::string& p, Blob& b) override { for (auto& r : d) if (r->read(p, b)) return true; return false; } };
std::shared_ptr<Resources> openDirs(const std::vector<std::string>& l) { auto r = std::make_shared<Dirs>(); for (auto& x : l) r->d.push_back(openDir(x)); return r; }

struct Watch : Resources {
    std::shared_ptr<Resources> in; fs::path root; std::function<bool()> rebuild; std::mutex m; std::condition_variable cv; std::vector<std::function<void()>> cb; bool stop = false; std::thread t; std::map<std::string, std::pair<fs::file_time_type, uintmax_t>> last;
    bool read(const std::string& p, Blob& b) override { return in->read(p, b); } void onChange(std::function<void()> f) override { std::lock_guard<std::mutex> l(m); cb.push_back(std::move(f)); }
    ~Watch() override { { std::lock_guard<std::mutex> l(m); stop = true; } cv.notify_all(); if (t.joinable()) t.join(); }
    std::map<std::string, std::pair<fs::file_time_type, uintmax_t>> scan() { std::map<std::string, std::pair<fs::file_time_type, uintmax_t>> r; std::error_code ec, e2; for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) { if (hidden(it->path())) { if (it->is_directory(e2)) it.disable_recursion_pending(); continue; } if (it->is_regular_file(e2)) r[S(it->path())] = {it->last_write_time(e2), it->file_size(e2)}; } return r; }
    void run() { last = scan(); while (true) { { std::unique_lock<std::mutex> l(m); if (cv.wait_for(l, std::chrono::milliseconds(300), [&] { return stop; })) return; } auto n = scan(); if (n == last) continue; std::this_thread::sleep_for(std::chrono::milliseconds(60)); last = scan(); if (rebuild && !rebuild()) continue; std::cerr << "w2n: recargado\n"; std::lock_guard<std::mutex> l(m); for (auto& f : cb) f(); } }  // la pausa deja terminar a los editores que escriben en varios pasos
};
std::shared_ptr<Resources> watchDir(std::shared_ptr<Resources> r, const std::string& root, std::function<bool()> rebuild) { auto w = std::make_shared<Watch>(); w->in = std::move(r); w->root = P(root); w->rebuild = std::move(rebuild); w->t = std::thread([p = w.get()] { p->run(); }); return w; }
}  // namespace w2n
