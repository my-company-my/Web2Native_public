// Web2Native — lectura y escritura de .w2n. Una sola función io() por tipo sirve para leer y para escribir.
#include "pack.h"
#include <algorithm>
#include <climits>
#include <cstring>
#include <filesystem>
#include <fstream>
#include "headless.h"

namespace w2n {
constexpr uint32_t kVersion = 2;
static uint32_t propHash() { static uint32_t h = [] { uint32_t x = 2166136261u; for (auto& p : props()) for (const char* c = p.name; *c; c++) x = (x ^ (uint8_t)*c) * 16777619u; return x; }(); return h; }  // detecta archivos de otra versión

struct Ar {  // archivo secuencial con comprobación de límites
    bool rd = false, bad = false; const uint8_t *p = nullptr, *e = nullptr; std::string* o = nullptr;
    std::vector<std::string>* tab = nullptr; std::unordered_map<std::string, uint32_t>* idx = nullptr; const std::vector<std::string_view>* strs = nullptr;
    void raw(void* d, size_t n) { if (rd) { if (bad || (size_t)(e - p) < n) { bad = true; memset(d, 0, n); return; } memcpy(d, p, n); p += n; } else o->append((char*)d, n); }
    void var(uint64_t& v) { if (!rd) { uint64_t x = v; do { uint8_t b = x & 127; x >>= 7; if (x) b |= 128; o->push_back((char)b); } while (x); } else { v = 0; for (int s = 0; s < 64; s += 7) { uint8_t b = 0; raw(&b, 1); v |= (uint64_t)(b & 127) << s; if (!(b & 128)) return; } bad = true; } }
    size_t count(size_t n) { uint64_t v = n; var(v); if (rd && v > (size_t)(e - p)) { bad = true; return 0; } return (size_t)v; }  // cada elemento ocupa al menos 1 byte
};
static void io(Ar& a, float& v) { uint8_t k = 0; if (!a.rd) { k = v == 0 && !std::signbit(v) ? 0 : v >= 0 && v < 254 && v == std::floor(v) ? (uint8_t)v : 254; if (v != v) k = 255; a.raw(&k, 1); if (k == 254) a.raw(&v, 4); } else { a.raw(&k, 1); if (k == 255) v = NaN; else if (k == 254) a.raw(&v, 4); else v = k; } }
static void io(Ar& a, bool& v) { uint8_t b = a.rd ? 0 : v; a.raw(&b, 1); v = b != 0; }
static void io(Ar& a, int& v) { uint64_t u = ((uint64_t)(int64_t)v << 1) ^ (uint64_t)((int64_t)v >> 63); a.var(u); v = (int)((int64_t)(u >> 1) ^ -(int64_t)(u & 1)); }
static void io(Ar& a, uint32_t& v) { uint64_t u = v; a.var(u); v = (uint32_t)u; }
static void io(Ar& a, uint8_t& v) { a.raw(&v, 1); }
static void io(Ar& a, char& v) { a.raw(&v, 1); }
template <class E> requires std::is_enum_v<E> static void io(Ar& a, E& v) { uint8_t b = (uint8_t)v; a.raw(&b, 1); v = (E)b; }
static void io(Ar& a, std::string& s) { uint32_t i = 0; if (!a.rd) { auto it = a.idx->find(s); if (it == a.idx->end()) { i = (uint32_t)a.tab->size(); (*a.idx)[s] = i; a.tab->push_back(s); } else i = it->second; } io(a, i); if (a.rd) { if (i >= a.strs->size()) { a.bad = true; s.clear(); } else s = (*a.strs)[i]; } }
template <class T> static void io(Ar& a, std::vector<T>& v) { size_t n = a.count(v.size()); if (a.rd) { v.clear(); v.resize(n); } for (auto& x : v) { if (a.bad) return; io(a, x); } }
static void io(Ar& a, std::shared_ptr<const std::map<std::string, std::string>>& v) { size_t n = a.count(v ? v->size() : 0); if (!a.rd) { if (v) for (auto& x : *v) { std::string k = x.first, y = x.second; io(a, k); io(a, y); } return; } if (!n) { v = nullptr; return; } auto m = std::make_shared<std::map<std::string, std::string>>(); for (size_t i = 0; i < n && !a.bad; i++) { std::string k, y; io(a, k); io(a, y); (*m)[k] = y; } v = m; }
static void io(Ar& a, std::optional<int>& v) { bool h = v.has_value(); io(a, h); int x = v.value_or(0); if (h) io(a, x); if (a.rd) { if (h) v = x; else v.reset(); } }
template <class X, class Y> static void io(Ar& a, std::pair<X, Y>& p) { io(a, p.first); io(a, p.second); }
static void io(Ar& a, Color& c) { io(a, c.kind); if (c.kind == Color::System) io(a, c.sys); if (c.kind == Color::RGB) { a.raw(&c.r, 1); a.raw(&c.g, 1); a.raw(&c.b, 1); a.raw(&c.a, 1); } else c.a = 255; }
static void io(Ar& a, CalcExpr& c) { static thread_local int d = 0; if (++d > 64) { a.bad = true; d--; return; } io(a, c.op); io(a, c.px); io(a, c.pct); io(a, c.k); io(a, c.args); if (a.rd && c.op != CalcExpr::Leaf && c.args.empty()) a.bad = true; d--; }
static void io(Ar& a, Length& l) { io(a, l.kind); if (l.kind == Length::Fixed) { io(a, l.px); io(a, l.pct); } if (l.kind == Length::Expr) { CalcExpr e; if (!a.rd) e = *l.expr; io(a, e); if (a.rd) l.expr = std::make_shared<CalcExpr>(e); } }
static void io(Ar& a, GradientStop& g) { io(a, g.color); io(a, g.pos); }
static void io(Ar& a, Gradient& g) { io(a, g.angle); io(a, g.radial); io(a, g.stops); }
static void io(Ar& a, Shadow& s);
static void io(Ar& a, Filter& f) { io(a, f.k); io(a, f.v); io(a, f.s); }
static void io(Ar& a, Shadow& s) { io(a, s.x); io(a, s.y); io(a, s.blur); io(a, s.spread); io(a, s.color); io(a, s.inset); }
static void io(Ar& a, TransformOp& t) { io(a, t.k); io(a, t.x); io(a, t.y); io(a, t.a); io(a, t.b); if (t.k == TransformOp::Matrix) for (float& f : t.m) io(a, f); }
static void io(Ar& a, Easing& e) { io(a, e.k); io(a, e.x1); io(a, e.y1); io(a, e.x2); io(a, e.y2); io(a, e.steps); io(a, e.jumpStart); if (e.steps < 1) e.steps = 1; }
static void io(Ar& a, Transition& t) { io(a, t.prop); io(a, t.dur); io(a, t.delay); io(a, t.ease); }
static void io(Ar& a, Animation& t) { io(a, t.name); io(a, t.dur); io(a, t.delay); io(a, t.iter); io(a, t.reverse); io(a, t.alternate); io(a, t.fillFwd); io(a, t.fillBack); io(a, t.paused); io(a, t.ease); }
static void io(Ar& a, TrackSize& t) { io(a, t.min); io(a, t.max); io(a, t.fr); io(a, t.fitContent); }
static void io(Ar& a, TrackList& t) { io(a, t.tracks); io(a, t.autoIndex); io(a, t.autoFit); io(a, t.autoTracks); io(a, t.names); if (t.autoIndex > (int)t.tracks.size() || (t.autoIndex >= 0 && t.autoTracks.empty())) a.bad = true; }
static void io(Ar& a, GridLine& g) { io(a, g.k); io(a, g.n); io(a, g.name); }
static void io(Ar& a, Token& t) { io(a, t.type); io(a, t.flags); if (t.type == Tok::Num || t.type == Tok::Pct || t.type == Tok::Dim) io(a, t.num); if (t.type < Tok::WS || t.type == Tok::Dim || t.type == Tok::Delim) io(a, t.s); }
static void io(Ar& a, Decl& d) { io(a, d.prop); io(a, d.custom); io(a, d.value); io(a, d.important); io(a, d.hasVar); if (d.prop >= (int)props().size() && !(d.prop >= 1000 && d.prop < 1000 + shorthandCount())) a.bad = true; }
static void io(Ar& a, Selector& s);
static void io(Ar& a, Simple& s) { io(a, s.k); io(a, s.name); io(a, s.value); io(a, s.op); io(a, s.ci); io(a, s.a); io(a, s.b); io(a, s.subs); }
static void io(Ar& a, Compound& c) { io(a, c.comb); io(a, c.parts); }
static void io(Ar& a, Selector& s) { io(a, s.chain); io(a, s.pseudo); io(a, s.spec); if (s.chain.empty()) a.bad = true; }
static void io(Ar& a, Rule& r) { io(a, r.selectors); io(a, r.decls); io(a, r.media); }
static void io(Ar& a, Keyframe& k) { io(a, k.at); io(a, k.decls); }
static void io(Ar& a, FontFace& f) { io(a, f.family); io(a, f.src); io(a, f.weight); io(a, f.italic); }
static void io(Ar& a, StyleSheet& s) { io(a, s.rules); io(a, s.media); io(a, s.fonts); io(a, s.warnings); size_t n = a.count(s.keyframes.size()); if (!a.rd) for (auto& k : s.keyframes) { std::string nm = k.first; io(a, nm); io(a, k.second); } else for (size_t i = 0; i < n && !a.bad; i++) { std::string nm; io(a, nm); io(a, s.keyframes[nm]); } for (auto& r : s.rules) if (r.media >= (int)s.media.size()) a.bad = true; }
// Estilo: máscara de bits con los campos distintos del valor inicial, y solo esos campos.
static void io(Ar& a, Style& s) {
    if (!a.rd) {
        std::vector<std::string> d, v; auto ser = [&](Style& x, std::vector<std::string>& out) { Style::visit(x, [&](auto& f) { std::string b; Ar k = a; k.o = &b; io(k, f); out.push_back(b); }); };
        Style d0; ser(d0, d); ser(s, v); std::string mask((v.size() + 7) / 8, 0), body; for (size_t i = 0; i < v.size(); i++) if (v[i] != d[i]) { mask[i / 8] |= 1 << (i % 8); body += v[i]; } a.o->append(mask); a.o->append(body);
    } else { size_t n = 0; Style::visit(s, [&](auto&) { n++; }); std::vector<uint8_t> m((n + 7) / 8); a.raw(m.data(), m.size()); size_t i = 0; Style::visit(s, [&](auto& f) { if (m[i / 8] >> (i % 8) & 1) io(a, f); i++; }); }
}

struct Hdr { char magic[4]; uint32_t version, props, platform; uint64_t strOff, strSize, dirOff, dirSize; };

bool Pack::open(Blob b, std::string& err) {
    Hdr h; if (b.size < sizeof h || memcmp(b.data, "W2N1", 4)) { err = "no es un archivo .w2n"; return false; } memcpy(&h, b.data, sizeof h);
    if (h.version != kVersion || h.props != propHash()) { err = "el .w2n es de otra versión de Web2Native: vuelve a compilarlo"; return false; }
    auto in = [&](uint64_t o, uint64_t n) { return o <= b.size && n <= b.size - o; }; if (!in(h.strOff, h.strSize) || !in(h.dirOff, h.dirSize)) { err = "archivo .w2n dañado"; return false; }
    mem = b; platform = (uint8_t)h.platform; Ar a; a.rd = true; a.p = b.data + h.strOff; a.e = a.p + h.strSize; size_t n = a.count(0); std::vector<uint32_t> len(n); for (auto& l : len) io(a, l); for (auto l : len) { if (a.bad || l > (size_t)(a.e - a.p)) { err = "tabla de textos dañada"; return false; } strings.push_back({(const char*)a.p, l}); a.p += l; }
    Ar d; d.rd = true; d.strs = &strings; d.p = b.data + h.dirOff; d.e = d.p + h.dirSize; io(d, manifest);
    for (int k = 0; k < 2; k++) { size_t c = d.count(0); for (size_t i = 0; i < c && !d.bad; i++) { std::string nm; uint64_t o, s; io(d, nm); d.var(o); d.var(s); if (!in(o, s)) d.bad = true; if (k) pages[nm] = {(size_t)o, (size_t)s}; else assets[nm] = {(size_t)o, (size_t)s}; } }
    if (d.bad) err = "directorio dañado"; else for (auto& x : assets) if (x.first[0] == 1) codeAdd(x.first.substr(1), {b.data + x.second.off, x.second.size, b.owner}); return !d.bad;
}
static std::vector<uint8_t> mediaBits(const std::vector<const StyleSheet*>& sh, const Env& e) { std::vector<uint8_t> r; for (auto* s : sh) for (auto& m : s->media) r.push_back(evalMedia(m, e)); return r; }

bool Pack::loadPage(const std::string& p, Engine& e) const {
    auto it = pages.find(p); Ar a; a.rd = true; a.strs = &strings; a.p = mem.data + it->second.off; a.e = a.p + it->second.size; Document& d = e.doc; if (d.root) { d.destroy(d.root); d.root = nullptr; }
    float w = 0, h = 0, fs = 0; bool vp = false; io(a, w); io(a, h); io(a, fs); io(a, vp); std::vector<uint8_t> bits; io(a, bits); size_t ns = a.count(0); std::vector<std::shared_ptr<Style>> st; for (size_t i = 0; i < ns && !a.bad; i++) { auto s = std::make_shared<Style>(); io(a, *s); st.push_back(s); }
    size_t nn = a.count(0); std::vector<Node*> nodes; nodes.reserve(nn); struct R { uint32_t s, b, f; }; std::vector<R> refs;
    for (size_t i = 0; i < nn && !a.bad; i++) {  // nodos en preorden; el padre siempre aparece antes
        uint32_t up = 0; io(a, up); bool tx = false; io(a, tx); std::string s; io(a, s); Node* n = tx ? d.text(s) : d.element(s); if (!tx) { io(a, n->attrs); R r; io(a, r.s); io(a, r.b); io(a, r.f); refs.push_back(r); io(a, n->placeholder); } else refs.push_back({0, 0, 0});
        if (i == 0) d.root = n; else { if (up == 0 || up > i) { a.bad = true; d.destroy(n); break; } Node* q = nodes[i - up]; n->parent = q; q->children.push_back(n); } nodes.push_back(n);
    }
    size_t sc = a.count(0); for (size_t i = 0; i < sc && !a.bad; i++) { uint32_t ni = 0; io(a, ni); std::string key; io(a, key); auto s = std::make_unique<StyleSheet>(); io(a, *s); if (ni < nodes.size()) e.author_.push_back({nodes[ni], key, std::move(s)}); }
    if (a.bad || !d.root || d.root->isText) { e.be_.log("error", "página dañada en el .w2n: " + p); e.author_.clear(); if (d.root) d.destroy(d.root); d.root = nullptr; d.parse("<p>Archivo dañado</p>"); return false; }
    for (auto& s : e.author_) for (auto& x : s.s->warnings) e.warnSet_.insert(x);
    bool ok = (uint8_t)e.env_.platform == platform && e.env_.systemFontSize == fs && (!vp || (e.env_.width == w && e.env_.height == h)) && mediaBits(e.sheets(), e.env_) == bits;
    if (ok) for (size_t i = 0; i < nodes.size(); i++) { auto g = [&](uint32_t k) { return k && k <= st.size() ? st[k - 1] : nullptr; }; nodes[i]->base = nodes[i]->style = g(refs[i].s); nodes[i]->before = g(refs[i].b); nodes[i]->after = g(refs[i].f); }
    return ok;
}

bool Pack::build(const std::vector<std::string>& dirs, const std::set<std::string>& skipFiles, const Manifest& man, const std::string& mjson, const Env& env, std::string& out, Stats& st, std::vector<std::string>& warnings, std::string& err, ScriptSink* sink) {
    namespace fs = std::filesystem; std::error_code ec; std::vector<std::string> files; std::map<std::string, fs::path> at; for (auto& dir : dirs) for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) { std::string n = it->path().filename().string(); if (n[0] == '.' || n == "node_modules" || n == "build") { if (it->is_directory()) it.disable_recursion_pending(); continue; } if (it->is_regular_file()) { std::string f = fs::relative(it->path(), dir).generic_string(); if (!skipFiles.count(f) && at.emplace(f, it->path()).second) files.push_back(f); } }
    if (ec) { err = "no se pudo leer la carpeta: " + ec.message(); return false; } std::sort(files.begin(), files.end()); struct Many : Resources { std::vector<std::shared_ptr<Resources>> d; bool read(const std::string& p, Blob& b) override { for (auto& r : d) if (r->read(p, b)) return true; return false; } }; auto many = std::make_shared<Many>(); for (auto& d : dirs) many->d.push_back(openDir(d)); std::shared_ptr<Resources> res = many; std::vector<std::string> tab; std::unordered_map<std::string, uint32_t> idx; Ar proto; proto.tab = &tab; proto.idx = &idx;
    auto ext = [](const std::string& f) { size_t d = f.rfind('.'); return d == std::string::npos ? "" : lower(f.substr(d + 1)); }; std::string body(sizeof(Hdr), 0); std::vector<std::pair<std::string, Page>> pg; std::vector<std::pair<std::string, Asset>> as; bool anyJs = false; std::set<std::string> linked; std::map<std::string, bool> mods; struct Inline { std::string text, name; bool module; }; std::vector<Inline> inl;
    for (auto& f : files) { if (ext(f) != "html" && ext(f) != "htm") continue;
        HeadlessBackend be(env); be.quiet = true; Engine e(be, res, man); e.runScripts = false; e.load(f); e.computeAll(); for (auto& w : e.warnings()) if (std::find(warnings.begin(), warnings.end(), w) == warnings.end()) warnings.push_back(w);
        bool js = false; std::set<std::string> names; Document::each(e.doc.root, [&](Node* n) { if (n->isText) return; js |= n->tag == "script"; for (auto& a : n->attrs) { js |= a.first.rfind("on", 0) == 0; if (a.first == "class") { size_t i = 0; while (i < a.second.size()) { size_t j = a.second.find_first_of(" \n\t\r", i); if (j == std::string::npos) j = a.second.size(); if (j > i) names.insert("." + a.second.substr(i, j - i)); i = j + 1; } } if (a.first == "id") names.insert("#" + a.second); } names.insert(n->tag); }); anyJs |= js;
        if (sink) { int n = 0; Document::each(e.doc.root, [&](Node* k) {  // el mismo criterio que Engine::runPageScripts
            if (k->isText) return; for (auto& a : k->attrs) if (a.first.rfind("on", 0) == 0) sink->handler(f, a.second); else if (a.first == "href" || a.first == "src" || a.first == "action") sink->link(f, a.second);
            if (k->tag != "script") return; std::string t = lower(k->attrOr("type")); if (!t.empty() && t != "module" && t.find("javascript") == std::string::npos) return; if (k->has("src") && !k->attrOr("src").empty()) { sink->scriptTag(resolvePath(f, k->attrOr("src")), t == "module"); return; }
            std::string s = sink->inlineScript(f, ++n, t == "module", k->textContent()); bool first = true; for (auto* c : k->children) if (c->isText) { c->data = first ? s : ""; first = false; } }); }
        // Sin JS, una regla con clases, ids o etiquetas ausentes nunca puede aplicarse: se elimina.
        for (auto& s : e.author_) { st.rules += s.s->rules.size(); if (js) continue; auto dead = [&](const Selector& k) { for (auto& c : k.chain) for (auto& p : c.parts) if ((p.k == Simple::Class && !names.count("." + p.name)) || (p.k == Simple::Id && !names.count("#" + p.name)) || (p.k == Simple::Tag && !names.count(p.name))) return true; return false; }; auto& r = s.s->rules; size_t b = r.size(); for (auto& x : r) x.selectors.erase(std::remove_if(x.selectors.begin(), x.selectors.end(), dead), x.selectors.end()); r.erase(std::remove_if(r.begin(), r.end(), [](auto& x) { return x.selectors.empty(); }), r.end()); st.dropped += b - r.size(); }
        { std::vector<Node*> now, later; Document::each(e.doc.root, [&](Node* n) { if (n->tag != "script") return; std::string t = lower(n->attrOr("type")); if (!t.empty() && t != "module" && t.find("javascript") == std::string::npos) return; (t == "module" || (n->has("defer") && n->has("src")) ? later : now).push_back(n); }); now.insert(now.end(), later.begin(), later.end()); size_t i = 0; for (auto* n : now) { bool m = lower(n->attrOr("type")) == "module"; std::string q = n->attrOr("src"); i++; if (!q.empty()) mods.emplace(resolvePath(f, q), m); else inl.push_back({n->textContent(), f + "#script" + std::to_string(i), m}); } }
        std::vector<std::string> sb; std::unordered_map<std::string, uint32_t> si; bool vp = false; auto ref = [&](const std::shared_ptr<Style>& s) -> uint32_t { if (!s) return 0; vp |= s->viewportDependent; std::string b; Ar a = proto; a.o = &b; Style c = *s; io(a, c); auto it = si.find(b); if (it != si.end()) return it->second; sb.push_back(b); return si[b] = (uint32_t)sb.size(); };
        std::string nb; Ar na = proto; na.o = &nb; std::vector<Node*> order; std::unordered_map<const Node*, uint32_t> pos; std::function<void(Node*)> walk = [&](Node* n) { pos[n] = (uint32_t)order.size(); order.push_back(n); for (auto* c : n->children) walk(c); }; walk(e.doc.root);
        for (auto* n : order) { uint32_t up = n->parent ? pos[n] - pos[n->parent] : 0; io(na, up); io(na, n->isText); std::string s = n->isText ? n->data : n->tag; if (n->isText && n->parent && n->parent->tag == "style") s.clear(); io(na, s); if (!n->isText) { io(na, n->attrs); uint32_t r = ref(n->base); io(na, r); r = ref(n->before); io(na, r); r = ref(n->after); io(na, r); io(na, n->placeholder); } }
        std::string pb; Ar a = proto; a.o = &pb; Env ev = e.env(); if (e.mixed_) { vp = true; ev.width = -1; }  /* sus colores se calculan al abrir */ io(a, ev.width); io(a, ev.height); io(a, ev.systemFontSize); io(a, vp); auto bits = mediaBits(e.sheets(), ev); io(a, bits); a.count(sb.size()); for (auto& s : sb) pb += s; a.count(order.size()); pb += nb;
        a.count(e.author_.size()); for (auto& s : e.author_) { uint32_t ni = pos[s.node]; io(a, ni); std::string key = s.node->tag == "style" ? "\n" + s.node->attrOr("media") : s.key; io(a, key); io(a, *s.s); if (s.node->tag == "link") linked.insert(resolvePath(f, s.node->attrOr("href"))); }
        pg.push_back({f, {body.size(), pb.size()}}); body += pb; st.pages++; st.nodes += order.size(); st.styles += sb.size(); std::error_code e2; st.source += fs::file_size(at[f], e2);
    }
    if (pg.empty()) { err = "no hay archivos .html en " + dirs.back(); return false; }
    for (auto& f : files) { std::string x = ext(f); if (x == "html" || x == "htm" || f == "w2n.json" || x == "w2n") continue; if (linked.count(f)) { std::error_code e2; st.source += fs::file_size(at[f], e2); if (!anyJs) continue; } Blob b; if (!res->read(f, b)) { err = "no se pudo leer " + f; return false; } std::string text; if (sink) { std::string old((const char*)b.data, b.size); text = sink->file(f, old); } else text.assign((const char*)b.data, b.size); while (body.size() % 16) body += '\0'; as.push_back({f, {body.size(), text.size()}}); body += text; st.assets++; }
    // Scripts compilados: el arranque no analiza su texto.
    if ((man.js.empty() || man.js == "quickjs") && anyJs && !sink) {  // con AOT ya van compilados en el ejecutable, y el bytecode volvería a meter su texto en el paquete
        std::set<std::string> done; auto add = [&](const std::string& src, const std::string& name, bool module) { if (src.size() <= 1500) return true; std::string k = "\x01" + codeKey(src, name, module), o; if (!done.insert(k).second) return true; if (!quickjsCompile(src, name, module, o)) return false; while (body.size() % 16) body += '\0'; as.push_back({k, {body.size(), o.size()}}); body += o; st.code++; return true; };
        add(std::string(kCommonJs, kCommonJsLen), "w2n:common", false); add(std::string(kRuntimeJs, kRuntimeJsLen), "w2n:runtime", false); add(std::string(kMediaJs, kMediaJsLen), "w2n:media", false);
        for (auto& f : files) { std::string x = ext(f); if (x != "js" && x != "mjs") continue; std::string t = res->text(f); auto h = mods.find(f); if (h != mods.end()) add(t, f, h->second); else if (x == "mjs" || !add(t, f, false)) add(t, f, true); } for (auto& s : inl) add(s.text, s.name, s.module);
    }
    std::string dirb; Ar d = proto; d.o = &dirb; std::string mj = mjson; io(d, mj); d.count(as.size()); for (auto& x : as) { std::string n = x.first; io(d, n); uint64_t o = x.second.off, s = x.second.size; d.var(o); d.var(s); } d.count(pg.size()); for (auto& x : pg) { std::string n = x.first; io(d, n); uint64_t o = x.second.off, s = x.second.size; d.var(o); d.var(s); }
    std::string strb; Ar s; s.o = &strb; s.count(tab.size()); for (auto& t : tab) { uint32_t l = (uint32_t)t.size(); io(s, l); } for (auto& t : tab) strb += t;
    Hdr h{}; memcpy(h.magic, "W2N1", 4); h.version = kVersion; h.props = propHash(); h.platform = (uint32_t)env.platform; h.strOff = body.size(); h.strSize = strb.size(); body += strb; h.dirOff = body.size(); h.dirSize = dirb.size(); body += dirb; memcpy(body.data(), &h, sizeof h); out = std::move(body); st.bytes = out.size(); return true;
}
}  // namespace w2n
