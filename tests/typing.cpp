// Web2Native — simula una vista de edición nativa: aplica teclas a su texto y avisa al motor. Uso: typing <html> <tecla>...
// Teclas: una palabra se escribe letra a letra; {enter} {back} {del} {left} {right} {home} {end} {sel:n} (selecciona n letras a la izquierda) {word:x} (una predicción reemplaza la palabra).
#include <filesystem>
#include <fstream>
#include <iostream>
#include "../core/app.h"
#include "../core/engine.h"
#include "../core/headless.h"
using namespace w2n;
static std::string joined(const TextContent& t) { std::string s; for (auto& r : t.runs) s += r.text; return s; }
int main(int n, char** a) {
    Env env; env.width = 400; env.height = 300; HeadlessBackend be(env); be.dir = "/tmp/w2n-typing/data"; std::filesystem::create_directories("/tmp/w2n-typing/app"); std::ofstream("/tmp/w2n-typing/app/index.html") << a[1]; std::ofstream("/tmp/w2n-typing/app/w2n.json") << "{\"name\":\"t\"}"; AppConfig c; std::string err; if (!openApp("/tmp/w2n-typing/app", "", c, err)) { std::cerr << err; return 1; }
    Engine e(be, c.res, c.manifest); e.load("index.html"); e.flush(); std::string o; e.eval("const E=document.querySelector('[contenteditable]');E.focus();const r=getSelection();r.selectAllChildren(E);r.collapseToEnd()", o); if (!o.empty()) std::cerr << o << "\n"; e.flush();
    ViewId v = 0; auto find = [&] { v = 0; for (auto& w : be.views) if (w.second.kind == ViewKind::Editor) v = w.first; }; find(); if (!v) { std::cout << "SIN VISTA\n"; return 1; }
    auto edit = [&](int s, int len, const std::string& t) { find(); std::string x = joined(be.views[v].text); be.sel[v] = {s + len16(t), s + len16(t)}; size_t p = at16(x, s), q = at16(x, s + len); x = x.substr(0, p) + t + x.substr(q); /* la vista ya tiene el texto nuevo */ e.onEdit(v, s, len, t); find(); };
    auto put = [&](const std::string& t) { auto [p, q] = be.sel[v]; edit(p, q - p, t); }; auto size = [&] { return len16(joined(be.views[v].text)); }; auto move = [&](int k) { k = std::max(0, std::min(size(), k)); be.sel[v] = {k, k}; e.onSelect(v, k, k); };
    auto step = [&](int k, int d) { std::string x = joined(be.views[v].text); if (d < 0) { if (k <= 0) return 0; int q = k - 1; return at16(x, q) == at16(x, k) ? q - 1 : len16(x.substr(0, at16(x, q))) != q ? q - 1 : q; } int q = k + 1; return len16(x.substr(0, at16(x, q))); };  /* no divide un par sustituto */
    for (int i = 2; i < n; i++) { std::string k = a[i]; auto [p, q] = be.sel[v]; if (k == "{enter}") put("\n"); else if (k == "{back}") { if (p != q) put(""); else if (p > 0) { int k0 = step(p, -1); edit(k0, p - k0, ""); } } else if (k == "{del}") { if (p != q) put(""); else if (p < size()) edit(p, step(p, 1) - p, ""); } else if (k == "{left}") move(step(p, -1)); else if (k == "{right}") move(step(p, 1)); else if (k == "{home}" || k == "{end}") { std::string x = joined(be.views[v].text); size_t b = at16(x, p); if (k == "{home}") { while (b > 0 && x[b - 1] != '\n') b--; } else while (b < x.size() && x[b] != '\n') b++; move(len16(x.substr(0, b))); }
        else if (k.rfind("{sel:", 0) == 0) { int s = p; for (int m = std::stoi(k.substr(5)); m > 0 && s > 0; m--) s = step(s, -1); be.sel[v] = {s, p}; e.onSelect(v, s, p); } else if (k.rfind("{word:", 0) == 0) { std::string x = joined(be.views[v].text), w = k.substr(6, k.size() - 7); size_t b = at16(x, p), s = b; while (s > 0 && isalnum((unsigned char)x[s - 1])) s--; int l = (int)(b - s); edit(p - l, l, w); }
        else for (size_t j = 0; j < k.size();) { size_t l = (unsigned char)k[j] >= 0xF0 ? 4 : (unsigned char)k[j] >= 0xE0 ? 3 : (unsigned char)k[j] >= 0xC0 ? 2 : 1; put(k.substr(j, l)); j += l; } }
    e.eval("document.title=E.innerHTML", o); std::cout << e.doc.root->attrOr("x"); e.eval("document.documentElement.setAttribute('x',E.innerHTML)", o); std::cout << e.doc.root->attrOr("x") << "\n" << joined(be.views[v].text) << "\n";
}
