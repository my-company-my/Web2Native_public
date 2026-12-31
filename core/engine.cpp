// Web2Native — cascada, movimiento, sincronización de vistas y eventos.
#include "engine.h"
#include "pack.h"
#include "webhost.h"
#include "audio.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstring>

namespace w2n {
double Engine::now() const { if (virtualClock) return now_; using namespace std::chrono; return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count(); }

Engine::Engine(Backend& b, std::shared_ptr<Resources> r, const Manifest& m) : be_(b), res_(std::move(r)), man_(m) { env_ = be_.environment(); mail_->be = &be_; if (res_) res_->onChange([this, m = mail_] { m->post([this] { std::string p = page_; load(p); flush(); }); }); }
void Engine::frameOrigin(const Engine& c, float& x, float& y) const { x = y = 0; Node* n = doc.byId(c.frameNode_); Box* b = n ? boxOf(n) : nullptr; if (!b) return; Rect r; absRect(b, r); x = r.x + b->b[3] + b->p[3]; y = r.y + b->b[0] + b->p[0]; if (auto it = views_.find((uint64_t)doc.root->id << 8); it != views_.end()) { x -= it->second.sx; y -= it->second.sy; } }
Engine::~Engine() { clearFrames(); be_.system(0, ".closeAll", "{}", "", {}); { std::lock_guard<std::mutex> l(mail_->m); mail_->be = nullptr; mail_->q.clear(); } workers_.clear(); audio_.reset(); gls_.clear(); canvas_.clear(); js_.reset(); }

void Engine::warn(const std::string& w) { if (warnSet_.insert(w).second) { warnings_.push_back(w); be_.log("warn", "[css] " + w); } }
void Engine::mark(Node* n, bool Node::*self, bool Node::*desc) { n->*self = true; for (Node* p = n->flat(); p && !(p->*desc); p = p->flat()) p->*desc = true; }
void Engine::stale(Node* n, Change c, Node* child) {
    if (!n || !doc.root || !doc.root->holds(n)) return; matchGen_++; bool all = full_ || styleDirty_ || sheetsDirty_ || indexDirty_ || index_.wide || containers_ || !doc.hosts.empty(); if (n->tag == "select" || n->tag == "option" || n->tag == "optgroup" || n->tag == "slot" || (c == Attr && n->tag == "fieldset")) full_ = true;
    if (c != State) { Node* e = n->isText ? n->parent : n; mark(e ? e : n, &Node::ldirty, &Node::ldesc); if (e && e->parent && (e->tag == "li" || e->tag == "br" || e->tag == "head" || e->tag == "title")) mark(e->parent, &Node::ldirty, &Node::ldesc); }
    if (all) styleDirty_ = true; else {
        auto st = [&](Node* k) { if (k && !k->isText) { mark(k, &Node::sdirty, &Node::sdesc); parts_ = true; } }; Node* p = n->parent;
        if (c == Text) { if (index_.usesEmpty) st(p); } else if (c == Children) { if (index_.usesNth || index_.usesEmpty || index_.usesSibling) st(index_.usesEmpty && index_.usesSibling && p ? p : n); else { st(child); if (index_.usesEdge) { int f = 0; for (size_t i = 0; i < n->children.size() && f < 2; i++) if (!n->children[i]->isText) { st(n->children[i]); f++; } f = 0; for (size_t i = n->children.size(); i-- > 0 && f < 2;) if (!n->children[i]->isText) { st(n->children[i]); f++; } } } }
        else st(index_.usesSibling && p ? p : n);
    }
    dirty_ = true; if (!inFlush_ && !framePending_) { framePending_ = true; be_.requestFrame(); }
}
/** Cambió el atributo style de un nodo: las reglas que coinciden con los demás nodos no cambian, así que no hay que volver a buscarlas. */
void Engine::invalidateStyleAttr(Node* n) { uint64_t g = matchGen_; if (index_.styleAttr == 2) Document::each(n, [](Node* k) { k->match.reset(); }); else if (index_.styleAttr == 1) n->match.reset(); else if (n->match) n->match->settled = false; if (index_.styleAttr >= 2) invalidate(); else stale(n, Attr); if (index_.styleAttr < 3) matchGen_ = g; }
void Engine::invalidate(bool styles) { matchGen_++; full_ = true; dirty_ = true; styleDirty_ |= styles; if (!inFlush_ && !framePending_) { framePending_ = true; be_.requestFrame(); } }

// ================================================================ carga
bool Engine::load(const std::string& page) {
    std::string path = page.substr(0, page.find_first_of("?#")); if (path.empty()) path = man_.main;
    dropOld(std::move(boxes_)); sticky_.clear(); nodeBox_.clear(); clearFrames(); hoverFrame_ = 0; resetMedia(); js_.reset(); motion_.clear(); hover_ = active_ = focus_ = nullptr; committed_.clear(); scrolled_.clear(); author_.clear(); images_.clear(); warnings_.clear(); warnSet_.clear();  nodeBox_.clear(); page_ = path; web_->base = path; usedPrecomputed = false; env_ = be_.environment(); web_->platform = env_.platform;
    // Las vistas de la página anterior se eliminan.
    be_.setChildren(0, {}); rootKids_.clear(); for (auto& v : views_) be_.destroyView(v.second.id); views_.clear(); viewKey_.clear();
    ua_ = StyleSheet(); ua_.parse(uaStylesheet(env_), true); indexDirty_ = sheetsDirty_ = true; bool pre = false;
    if (auto* pk = res_->pack(); pk && pk->hasPage(path)) pre = pk->loadPage(path, *this);
    else { bool ok; std::string html = res_->text(path, &ok); if (!ok) { be_.log("error", "no se encontró la página: " + path); doc.parse("<h2>No se encontró la página</h2><p>" + path + "</p>"); } else doc.parse(html); }
    if (Node* t = doc.find("title")) { title_ = t->textContent(); be_.setTitle(title_); } else be_.setTitle(title_ = man_.title.empty() ? man_.name : man_.title);
    initForms(doc.root); dirty_ = full_ = true; parts_ = false; styleDirty_ = !pre; usedPrecomputed = fresh_ = pre;
    if (runScripts) { runPageScripts(); wakeMedia(); }
    if (Node* a = nullptr; (Document::each(doc.root, [&](Node* n) { if (!a && !n->isText && n->has("autofocus")) a = n; }), a)) setFocus(a, false);
    invalidate(styleDirty_); return true;
}
void Engine::initForms(Node* root) {
    Document::each(root, [&](Node* n) {
        if (n->tag == "video" || n->tag == "audio") { newMedia_.push_back(n->id); if (!framePending_ && !inFlush_) { framePending_ = true; be_.requestFrame(); } }
        if (n->isText) return;
        if (n->tag == "input") { if (!n->dirtyValue) n->value = n->attrOr("value"); if (!n->dirtyChecked) n->checked = n->has("checked"); }
        else if (n->tag == "textarea") { if (!n->dirtyValue) { n->value = n->textContent(); if (!n->value.empty() && n->value[0] == '\n') n->value.erase(0, 1); } }
        else if (n->tag == "select" && !n->dirtyValue) { int i = 0, s = -1, first = -1; Document::each(n, [&](Node* o) { if (o->tag != "option") return; if (o->has("selected")) s = i; if (first < 0 && !o->has("disabled")) first = i; i++; }); selectOption(n, s >= 0 ? s : first); }
    });
}
bool selectOption(Node* sel, int idx) {
    int i = 0; bool ok = false; sel->selected = -1; sel->value.clear();
    Document::each(sel, [&](Node* o) { if (o->tag != "option") return; if (i == idx) { o->setAttr("selected", ""); sel->selected = i; sel->value = o->has("value") ? o->attrOr("value") : o->textContent(); ok = true; } else o->removeAttr("selected"); i++; }); return ok;
}
void Engine::rebuildSheets() {
    if (!sheetsDirty_) return; sheetsDirty_ = false; std::vector<Sheet> old = std::move(author_); author_.clear();
    auto adopt = [&](Node* n, const Node* scope) { for (size_t i = 0; i < n->sheets.size(); i++) { std::string key = "\x01" + std::to_string(i) + "\n" + n->sheets[i]; bool have = false; for (auto& o : old) if (!have && o.node == n && o.key == key && o.s) { o.s->scope = scope; author_.push_back(std::move(o)); have = true; } if (have) continue; Sheet s{n, key, std::make_unique<StyleSheet>()}; s.s->scope = scope; s.s->parse(n->sheets[i], false); for (auto& w : s.s->warnings) warn(w); author_.push_back(std::move(s)); } };
    Document::each(doc.root, [&](Node* n) {
        if (n->isText) return; bool link = n->tag == "link" && lower(n->attrOr("rel")).find("stylesheet") != std::string::npos; if (n->tag == "#shadow-root") { adopt(n, n); return; } if (!link && n->tag != "style") return; const Node* sc = n->tree(); if (!sc->host) sc = nullptr; struct Tail { std::function<void()> f; ~Tail() { f(); } } tail{[&, n, sc] { if (n->tag == "style") adopt(n, sc); }};
        std::string key = link ? n->attrOr("href") : n->textContent(); key += "\n" + n->attrOr("media");
        for (auto& o : old) if (o.node == n && o.key == key && o.s) { o.s->scope = sc; author_.push_back(std::move(o)); return; }
        Sheet s{n, key, std::make_unique<StyleSheet>()}; s.s->scope = sc; std::string base = page_, css;
        if (link) { std::string h = n->attrOr("href"); if (h.find("://") != std::string::npos || h.rfind("//", 0) == 0) { warn("hoja remota no cargada: " + h); return; } base = resolvePath(page_, h); bool ok; css = res_->text(base, &ok); if (!ok) { warn("no se encontró la hoja: " + h); return; } } else css = n->textContent();
        int m = -1; if (n->has("media")) { s.s->media.push_back(tokenizeCss(n->attrOr("media"))); m = 0; }
        // Las rutas de @import y @font-face son relativas a la hoja que las contiene.
        std::function<std::string(const std::string&, const std::string&)> imp = [&](const std::string& from, const std::string& u) { bool ok; std::string t = res_->text(resolvePath(from, u), &ok); if (!ok) warn("no se encontró @import: " + u); return t; };
        s.s->parse(css, false, [&](const std::string& u) { return imp(base, u); }, m); for (auto& f : s.s->fonts) f.src = resolvePath(base, f.src); for (auto& w : s.s->warnings) warn(w); author_.push_back(std::move(s));
    });
    adopt(doc.root, nullptr);
    for (auto& s : author_) for (auto& f : s.s->fonts) { Blob b; if (res_->read(f.src, b)) be_.registerFont({f.family, f.weight, f.italic}, b), measures_.clear(); else warn("no se encontró la fuente: " + f.src); }
    indexDirty_ = true;
}
std::vector<const StyleSheet*> Engine::sheets() const { std::vector<const StyleSheet*> v{&ua_}; for (auto& a : author_) v.push_back(a.s.get()); return v; }

// ================================================================ cascada
bool Engine::substitute(const Tokens& in, const CustomProps* cp, Tokens& out, int depth) {
    if (depth > 20) return false;
    for (size_t i = 0; i < in.size(); i++) {
        if (!in[i].func("var") && !in[i].func("env")) { out.push_back(in[i]); continue; }
        bool isEnv = in[i].func("env"); size_t j = i + 1; int d = 1; size_t comma = 0; std::string name; for (; j < in.size(); j++) { if (in[j].is(Tok::Func) || in[j].is(Tok::LParen)) d++; else if (in[j].is(Tok::RParen) && --d == 0) break; else if (d == 1 && in[j].is(Tok::Comma) && !comma) comma = j; else if (name.empty() && in[j].is(Tok::Ident)) name = in[j].s; }
        const Tokens* v = nullptr; if (cp && !isEnv) { auto it = cp->find(name); if (it != cp->end()) v = &it->second; } size_t mark = out.size(); bool ok = false; if (v) ok = substitute(*v, cp, out, depth + 1);
        if (!ok && isEnv && !comma && name.rfind("safe-area-inset-", 0) == 0) { Token z; z.type = Tok::Dim; z.num = 0; z.s = "px"; out.push_back(z); i = j; continue; }  // la ventana ya evita las barras del sistema
        if (!ok) { out.resize(mark); if (!comma) return false; size_t c = comma + 1; while (c < j && in[c].is(Tok::WS)) c++; if (!substitute(Tokens(in.begin() + c, in.begin() + j), cp, out, depth + 1)) return false; } i = j;
    }
    return true;
}
void Engine::applyDecl(Style& s, const Style* parent, int prop, const Tokens& v, ParseCtx& c) {
    auto& p = props()[prop];
    if (v.size() == 1 && v[0].is(Tok::Ident)) {
        const Token& t = v[0]; bool inh = t.ident("inherit"), ini = t.ident("initial"), un = t.ident("unset") || t.ident("revert");
        if (inh || ini || un) { if (inh && !p.inherited) usedInherit_ = true; static Style d0; Style d = d0; d.fontSize = env_.systemFontSize; if (!parent && (inh || un)) { p.copy(s, d); return; } p.copy(s, inh || (un && p.inherited) ? *parent : d); return; }
    }
    p.parse(s, v, c);
}
// @container: la condición se evalúa con el tamaño que tuvo el contenedor en el último cálculo de posiciones.
bool Engine::inContainer(const Node* n, const StyleSheet& sh, int i) {
    for (; i >= 0; i = sh.containers[i].up) { auto& c = sh.containers[i]; bool ok = false; for (const Node* p = n->flat(); p; p = p->flat()) { if (!p->style || !p->style->containerType) continue; if (!c.name.empty() && std::find(p->style->containerName.begin(), p->style->containerName.end(), c.name) == p->style->containerName.end()) continue; ok = p->cw >= 0 && evalContainer(c.cond, p->cw, p->ch, p->style->containerType == 2, *p->style); break; } if (!ok) return false; } return true;
}
Style Engine::cascade(Node* n, const Style* parent, PseudoEl pe, bool& any, bool* same) {
    uint64_t gen = matchGen_ << 20 | (indexGen_ & 0xFFFFF); if (!n->match) n->match = std::make_unique<MatchCache>(); MatchCache& mc = *n->match; if (mc.gen != gen) { mc.gen = gen; mc.done = 0; mc.settled = false; }
    auto reusable = [&](const std::shared_ptr<Style>& from) { return n->base && from.get() == parent && (n->baseFrom == from || (from && n->baseFrom && !n->baseInherit && parent->sameInherited(*n->baseFrom))); };
    if (same && mc.settled) { std::shared_ptr<Style> from = n->parent ? n->parent->style : nullptr; if (mc.rem == rem() && reusable(from)) { n->baseFrom = from; *same = true; any = true; return {}; } }
    std::vector<MatchedRule>& found = mc.rules[(int)pe]; if (!(mc.done >> (int)pe & 1)) { mc.done |= 1 << (int)pe; found.clear(); std::vector<MatchedRule>& ms = found;
    auto look = [&](const std::vector<RuleIndex::Ref>& v) { for (auto& r : v) if (r.sel->pseudo == pe && matchesIn(*r.sel, n, r.sheet->scope, r.rule->ua) && (r.rule->container < 0 || inContainer(n, *r.sheet, r.rule->container))) ms.push_back({r.layer, r.sel->spec, r.order, &r.rule->decls}); };
    if (auto* a = n->attr("id")) if (auto it = index_.id.find(*a); it != index_.id.end()) look(it->second);
    if (auto* a = n->attr("class")) { size_t i = 0; while (i < a->size()) { size_t j = a->find_first_of(" \t\n\r\f", i); if (j == std::string::npos) j = a->size(); if (j > i) { std::string k = a->substr(i, j - i); bool dup = a->rfind(k, i ? i - 1 : 0) == 0 && i; (void)dup; if (auto it = index_.cls.find(k); it != index_.cls.end()) look(it->second); } i = j + 1; } }
    if (auto it = index_.tag.find(n->tag); it != index_.tag.end()) look(it->second); look(index_.any); }
    std::vector<MatchedRule> ms = found;
    if (same) {
        std::string k; auto put = [&](const auto& v) { k.append((const char*)&v, sizeof v); }; put(indexGen_); put(rem()); for (auto& m : ms) put(m.d); bool all = isSvgTag(n->tag); for (auto* t : {"img", "canvas", "video", "table", "td", "th", "button", "input", "select", "textarea"}) all |= n->tag == t;  // en estas etiquetas también cuentan otros atributos
        for (auto& a : n->attrs) if (all || a.first == "style") { put(a.first.size()); k += a.first; put(a.second.size()); k += a.second; } const std::shared_ptr<Style> from = n->parent ? n->parent->style : nullptr;
        mc.settled = true; mc.rem = rem(); if (n->baseKey == k && reusable(from)) { n->baseFrom = from; *same = true; return {}; } n->baseKey = std::move(k); n->baseFrom = from; usedInherit_ = false;
    }
    std::vector<Decl> inlineD; if (pe == PseudoEl::None) if (auto* a = n->attr("style"); a && !a->empty()) { std::vector<std::string> w; inlineD = parseDecls(*a, &w); for (auto& x : w) warn(x); ms.push_back({1 << 21, 0, UINT_MAX, &inlineD}); }
    if ((pe == PseudoEl::Before || pe == PseudoEl::After) && !ms.empty()) {  // sin content no hay pseudoelemento. Reglas como «*, ::before, ::after» de Tailwind coinciden con todos los nodos
        static const int contentId = propId("content"), allId = shorthandId("all"); bool has = false; for (auto& m : ms) for (auto& d : *m.d) has |= d.prop == contentId || d.prop == allId; if (!has) ms.clear(); }
    any = !ms.empty(); Style s; s.fontSize = env_.systemFontSize; if (parent) s.inheritFrom(*parent); if (pe != PseudoEl::None && !any) return s;
    std::stable_sort(ms.begin(), ms.end(), [](auto& a, auto& b) { return a.layer != b.layer ? a.layer < b.layer : a.spec != b.spec ? a.spec < b.spec : a.order < b.order; });
    std::vector<const Decl*> ds; for (auto& m : ms) for (auto& d : *m.d) if (!d.important) ds.push_back(&d); size_t normal = ds.size(); std::vector<int> dl(normal, 0); { size_t k = 0; for (auto& m : ms) for (auto& d : *m.d) if (!d.important) dl[k++] = m.layer; }
    bool imp = false; for (auto& m : ms) for (auto& d : *m.d) imp |= d.important; if (imp) { std::stable_sort(ms.begin(), ms.end(), [](auto& a, auto& b) { auto r = [](int l) { return l == 0 ? 1 << 22 : l < 1 << 20 ? (1 << 20) - l : l == 1 << 20 ? 0 : l; }; return r(a.layer) < r(b.layer); }); for (auto& m : ms) for (auto& d : *m.d) if (d.important) { ds.push_back(&d); dl.push_back(m.layer); } }  // con !important el orden de las capas se invierte
    static const std::vector<uint8_t> look3 = [] { std::vector<uint8_t> r; auto f = [&](std::string n) -> uint8_t { return n == "background" || n == "background-color" || n == "background-image" ? 1 : n == "border" || (n.rfind("border", 0) == 0 && n.find("radius") == std::string::npos && n.find("spacing") == std::string::npos && n.find("collapse") == std::string::npos) ? 2 : n.rfind("padding", 0) == 0 ? 4 : n == "font-size" ? 8 : 0; }; for (auto& p : props()) r.push_back(f(p.name)); return r; }(); if (pe == PseudoEl::None) for (size_t i = 0; i < ds.size(); i++) if (dl[i]) { int p = ds[i]->prop; if (p < 0) continue; if (p < 1000) s.authorLook |= look3[p]; else { std::string n = propName(p); s.authorLook |= n == "background" ? 1 : n == "padding" ? 4 : n == "all" ? 15 : n == "font" ? 8 : n.rfind("border", 0) == 0 && n != "border-radius" ? 2 : 0; } }
    if (pe == PseudoEl::None && isSvgTag(n->tag)) for (auto& a : n->attrs) { static const std::set<std::string> pres{"fill", "stroke", "stroke-width", "stroke-linecap", "stroke-linejoin", "stroke-miterlimit", "stroke-dasharray", "stroke-dashoffset", "fill-rule", "clip-rule", "fill-opacity", "stroke-opacity", "text-anchor", "dominant-baseline", "color", "display", "visibility", "opacity", "font-size", "font-family", "font-weight", "font-style", "pointer-events"}; if ((n->tag == "svg" && (a.first == "width" || a.first == "height")) || pres.count(a.first)) { ParseCtx c0{&env_, parent}; Tokens t = tokenizeCss(a.second); if (int id = propId(a.first); id >= 0) { if (t.size() == 1 && t[0].is(Tok::Num) && (a.first == "width" || a.first == "height" || a.first == "font-size")) { t[0].type = Tok::Dim; t[0].s = "px"; } applyDecl(s, parent, id, t, c0); } } }
    std::function<Color(const Color&)> real = [&](const Color& k) { mixed_ = true; Color r = k.kind == Color::Current ? s.color.kind == Color::Current && parent ? parent->color : s.color : k; return r.kind == Color::System ? be_.resolve(r.sys) : r; }; struct Mix { const std::function<Color(const Color&)>* old = gMixColor; ~Mix() { gMixColor = old; } } mix; gMixColor = &real;
    ParseCtx c{&env_, parent}; c.rootFontSize = n == doc.root ? 16 : rem(); if (containers_) for (const Node* p = n->flat(); p; p = p->flat()) if (p->style && p->style->containerType) { c.cw = p->cw; c.ch = p->style->containerType == 2 ? p->ch : -1; break; }
    if (pe == PseudoEl::None && (n->tag == "img" || n->tag == "canvas" || n->tag == "video" || n->tag == "iframe" || n->tag == "table" || n->tag == "td" || n->tag == "th")) for (int i = 0; i < 2; i++) if (auto* a = n->attr(i ? "height" : "width"); n->tag == "iframe" && !a) (i ? s.height : s.width) = Length::fixed(i ? 150 : 300); else if (a) { char* e; float v = strtof(a->c_str(), &e); if (e != a->c_str()) (i ? s.height : s.width) = *e == '%' ? Length::percent(v / 100) : Length::fixed(v); }
    std::shared_ptr<CustomProps> cp; for (auto* d : ds) if (!d->custom.empty()) { if (!cp) cp = s.custom ? std::make_shared<CustomProps>(*s.custom) : std::make_shared<CustomProps>(); if (d->value.size() == 1 && d->value[0].ident("initial")) cp->erase(d->custom); else (*cp)[d->custom] = d->value; } if (cp) s.custom = pe == PseudoEl::None && n->base && n->base->custom && *n->base->custom == *cp ? n->base->custom : cp;  // si las variables no cambian, se queda el mismo puntero y los hijos no se recalculan
   
    static const int fontSh = shorthandId("font"), allSh = shorthandId("all");
    for (int phase = 0; phase < 2; phase++) for (auto* d : ds) {
        if (d->prop < 0) continue; bool sh = d->prop >= 1000; if (sh ? (phase == 0 && d->prop != fontSh && d->prop != allSh) : props()[d->prop].phase != phase) continue;
        if (!d->hasVar) { applyDecl(s, parent, d->prop, d->value, c); continue; }
        Tokens v; if (!substitute(d->value, s.custom.get(), v, 0)) { if (!sh) applyDecl(s, parent, d->prop, {Token{Tok::Ident, 0, 0, "unset"}}, c); continue; }
        while (!v.empty() && v.back().is(Tok::WS)) v.pop_back(); size_t b = 0; while (b < v.size() && v[b].is(Tok::WS)) b++; v.erase(v.begin(), v.begin() + b);
        if (!sh) { applyDecl(s, parent, d->prop, v, c); continue; } std::vector<std::pair<int, Tokens>> ex; if (expandShorthand(propName(d->prop), v, ex)) for (auto& e : ex) if (props()[e.first].phase == phase) applyDecl(s, parent, e.first, e.second, c);
    }
    // Un control con fondo o borde del autor pierde el aspecto nativo y recibe los valores que usan los navegadores para lo que no se declaró.
    if (pe == PseudoEl::None && (s.authorLook & 3) && s.appearance == Appearance::Auto && (n->tag == "button" || n->tag == "input" || n->tag == "select" || n->tag == "textarea")) {
        std::string ty = n->inputType(); bool b = n->tag == "button" || ty == "button" || ty == "submit" || ty == "reset", fixed = ty == "checkbox" || ty == "radio" || ty == "range" || ty == "color" || ty == "file" || ty == "hidden";
        if (fixed) s.authorLook &= 4; else { float w = n->tag == "select" ? 1 : 2; if (!(s.authorLook & 2)) for (int i = 0; i < 4; i++) { s.borderWidth[i] = w; s.borderStyle[i] = BorderStyle::Solid; s.borderColor[i] = Color::rgba(118, 118, 118); } if (!(s.authorLook & 1)) s.background = Color::system(b ? SysColor::ButtonFace : SysColor::Field); if (!(s.authorLook & 4)) for (int i = 0; i < 4; i++) s.padding[i] = Length::fixed(i % 2 ? (b ? 6.f : n->tag == "select" ? 4.f : 2.f) : 1.f); }
    }
    if (s.svg) for (auto& kv : *s.svg) if (kv.second.find("var(") != std::string::npos) { auto m = std::make_shared<std::map<std::string, std::string>>(*s.svg); for (auto& q : *m) if (q.second.find("var(") != std::string::npos) { Tokens t; if (substitute(tokenizeCss(q.second), s.custom.get(), t, 0)) { q.second = tokensToString(t); q.second.erase(0, q.second.find_first_not_of(' ')); } } s.svg = m; break; }  // stroke="var(--x)"
    s.viewportDependent = c.viewport; if (same) n->baseInherit = usedInherit_;
    // overflow: visible junto a otro valor se calcula como auto.
    if (s.overflowX != s.overflowY) { if (s.overflowX == Overflow::Visible) s.overflowX = Overflow::Auto; if (s.overflowY == Overflow::Visible) s.overflowY = Overflow::Auto; }
    if (s.position == Position::Absolute || s.position == Position::Fixed) s.floating = Float::None; if (s.floating != Float::None && parent && (parent->display == Display::Flex || parent->display == Display::InlineFlex || parent->display == Display::Grid || parent->display == Display::InlineGrid)) s.floating = Float::None;
    if (s.position == Position::Absolute || s.position == Position::Fixed || s.floating != Float::None) { if (s.display == Display::Inline || s.display == Display::InlineBlock) s.display = Display::Block; else if (s.display == Display::InlineFlex) s.display = Display::Flex; else if (s.display == Display::InlineGrid) s.display = Display::Grid; }
    return s;
}
// Elementos con la misma etiqueta, los mismos atributos y padres equivalentes tienen el mismo estilo si ninguna regla depende de su posición: comparten el objeto.
static int edgeOf(const Node* n) { int r = 0; auto& k = n->parent->children; for (auto* c : k) if (!c->isText) { r = c == n; break; } for (size_t i = k.size(); i-- > 0;) if (!k[i]->isText) { r |= (k[i] == n) << 1; break; } return r; }
std::shared_ptr<Style> Engine::shareStyle(Node* n) {
    n->twin = ++twins_; if (!n->parent || index_.wide || index_.usesNth || index_.usesSibling || index_.usesEmpty || !doc.hosts.empty() || depth_ >= shares_.size()) return nullptr;
    auto busy = [&](const Node* k) { return k->hover || k->active || k->focus || k->top || k->undefined || k->tag == "input" || k->tag == "button" || k->tag == "select" || k->tag == "textarea" || k->tag == "option" || (!motion_.empty() && motion_.count(k->id)); }; if (busy(n)) return nullptr; for (auto& a : n->attrs) if (a.first == "style" || (a.first == "id" && (index_.usesIdAttr || index_.ids.count(a.second)))) return nullptr;
    auto& l = shares_[depth_]; for (size_t i = l.size(); i-- > 0;) { const Node* o = l[i].first; if (o->tag != n->tag || o->parent->twin != n->parent->twin || (index_.usesEdge && edgeOf(o) != edgeOf(n))) continue; auto eq = [](const Node* x, const Node* y) { for (auto& a : x->attrs) if (a.first != "id") { auto* v = y->attr(a.first); if (!v || *v != a.second) return false; } return true; }; if (eq(o, n) && eq(n, o)) { n->twin = o->twin; return l[i].second; } }
    return nullptr;
}
void Engine::computeNode(Node* n, const Style* parent) {
    if (n->isText) return; bool any = false, same = false; auto nb = shareStyle(n); const bool fresh = !nb; if (!nb) { Style r = cascade(n, parent, PseudoEl::None, any, &same); nb = same ? n->base : std::make_shared<Style>(std::move(r)); }
    if (depth_ < shares_.size() && fresh && n->parent) { bool id = false; for (auto& a : n->attrs) id |= a.first == "style" || (a.first == "id" && index_.ids.count(a.second)); if (!id && !n->hover && !n->active && !n->focus && !n->top && !n->undefined && !motion_.count(n->id) && nb->animation.empty()) { auto& c = shares_[depth_]; if (c.size() >= 8) c.erase(c.begin()); c.push_back({n, nb}); } }
    if (!same && n->base && (!nb->transition.empty()) && nb->display != Display::None && n->base->display != Display::None) startTransitions(n, *n->base, *nb);
    n->sdirty = n->sdesc = false; auto was = std::array{n->before, n->after, n->selection, n->backdrop}; Color hint = n->placeholder; n->base = nb; { auto k = motionStyle(n, nb); if (n->style && Style::same(*n->style, *k)) { if (k == nb) n->base = n->style; } else { if (!full_) { mark(n, &Node::ldirty, &Node::ldesc); if (n->style && (!(n->style->background == k->background) || !n->style->gradient.empty() || !k->gradient.empty())) Document::each(n, [&](Node* c) { if (c->tag == "input" || c->tag == "select" || c->tag == "textarea" || c->tag == "progress" || c->tag == "meter" || c->tag == "button") mark(c, &Node::ldirty, &Node::ldesc); }); }  /* el tema de los controles sale del fondo que tienen debajo */ n->style = k; } } const Style* s = n->style.get();
    struct Cmp { Engine& e; Node* n; const std::array<std::shared_ptr<Style>, 4>& w; Color h; ~Cmp() { if (e.full_) return; auto eq = [](std::shared_ptr<Style>& a, const std::shared_ptr<Style>& b) { if (!a || !b) return !a && !b; if (!Style::same(*a, *b)) return false; a = b; return true; }; bool ok = eq(n->before, w[0]) & eq(n->after, w[1]) & eq(n->backdrop, w[3]) & (n->placeholder == h); if (!eq(n->selection, w[2])) e.full_ = true; if (!ok) e.mark(n, &Node::ldirty, &Node::ldesc); } } cmp{*this, n, was, hint};
    auto pse = [&](PseudoEl p) -> std::shared_ptr<Style> { bool a; Style k = cascade(n, s, p, a); return a && k.hasContent ? std::make_shared<Style>(std::move(k)) : nullptr; };
    if (s->display == Display::None) { n->before = n->after = nullptr; Document::each(n, [&](Node* k) { k->sdirty = k->sdesc = false; if (k != n) k->base = k->style = nullptr; }); return; }
    if (index_.usesSelection) { bool a; Style k = cascade(n, s, PseudoEl::Selection, a); n->selection = a ? std::make_shared<Style>(std::move(k)) : nullptr; } else n->selection = nullptr; containers_ |= s->containerType != 0;
    if (n->top) { bool a; Style k = cascade(n, s, PseudoEl::Backdrop, a); k.display = Display::Block; k.position = Position::Fixed; for (auto& i : k.inset) i = Length::fixed(0); n->backdrop = std::make_shared<Style>(std::move(k)); } else n->backdrop = nullptr;
    n->before = pse(PseudoEl::Before); n->after = pse(PseudoEl::After);
    if (n->tag == "input" || n->tag == "textarea") { bool a; Style k = cascade(n, s, PseudoEl::Placeholder, a); n->placeholder = a ? k.color : Color::system(SysColor::Placeholder); }
    depth_++; for (auto* c : n->shown()) computeNode(c, s); depth_--;
    if (n->shadow) for (auto* c : n->children) if (!c->slot) Document::each(c, [](Node* k) { k->base = k->style = nullptr; });
}
// Recalcula solo los elementos marcados y lo que heredan sus descendientes.
void Engine::computeParts(Node* n, const Style* parent) { if (n->isText) return; if (n->sdirty) { computeNode(n, parent); return; } if (!n->sdesc) return; n->sdesc = false; if (!n->style || n->style->display == Display::None) { Document::each(n, [](Node* k) { k->sdirty = k->sdesc = false; }); return; } depth_++; for (auto* c : n->shown()) computeParts(c, n->style.get()); depth_--; }
void Engine::computeAll() {
    rebuildSheets(); if (indexDirty_) { index_.build(sheets(), env_); indexGen_++; indexDirty_ = false; } if (!doc.hosts.empty()) doc.assignSlots(); containers_ = false; for (auto& l : shares_) l.clear(); depth_ = 0; computeNode(doc.root, nullptr); for (auto& l : shares_) l.clear();
    for (auto it = motion_.begin(); it != motion_.end();) it = doc.byId(it->first) && (!it->second.trans.empty() || !it->second.anims.empty()) ? std::next(it) : motion_.erase(it);
}

// ================================================================ transiciones y animaciones
void Engine::flatten(Style& s) {  // resuelve colores del sistema y currentcolor para poder interpolar
    auto f = [&](Color& c) { if (c.kind == Color::Current) c = s.color; if (c.kind == Color::System) c = be_.resolve(c.sys); }; f(s.color); f(s.background); for (auto& c : s.borderColor) f(c); for (auto& h : s.shadow) f(h.color);
}
static bool transMatch(const std::string& t, const char* p) { if (t == "all" || t == p) return true; size_t n = t.size(); if (t == "inset") return !strcmp(p, "top") || !strcmp(p, "right") || !strcmp(p, "bottom") || !strcmp(p, "left"); if (t == "gap") return !strcmp(p, "row-gap") || !strcmp(p, "column-gap"); if (t == "border-radius") return strstr(p, "-radius") != nullptr; if (t == "border-color") return !strncmp(p, "border-", 7) && strstr(p, "-color"); if (t == "border-width") return !strncmp(p, "border-", 7) && strstr(p, "-width"); return !strncmp(p, t.c_str(), n) && p[n] == '-'; }
void Engine::startTransitions(Node* n, const Style& oldBase, const Style& nb) {
    if (env_.reducedMotion) { motion_[n->id].trans.clear(); return; } auto& ps = props(); auto& M = motion_[n->id]; static const int skipA = propId("transition"), skipB = propId("animation");
    for (int i = 0; i < (int)ps.size(); i++) {
        if (!ps[i].lerp || !strncmp(ps[i].name, "transition", 10) || !strncmp(ps[i].name, "animation", 9) || ps[i].equal(oldBase, nb)) continue; (void)skipA; (void)skipB;
        const Transition* tr = nullptr; for (auto& t : nb.transition) if (transMatch(t.prop, ps[i].name)) tr = &t; M.trans.erase(std::remove_if(M.trans.begin(), M.trans.end(), [&](auto& t) { return t.prop == i; }), M.trans.end()); if (!tr || tr->dur <= 0) continue;
        if (ps[i].name == std::string("display") || ps[i].name == std::string("position") || ps[i].name == std::string("content")) continue;
        Trans t{i, *n->style, nb, now(), tr->dur, tr->delay, tr->ease}; flatten(t.from); flatten(t.to); Style probe = t.from; ps[i].lerp(probe, t.from, t.to, .25f); if (ps[i].equal(probe, t.from) && ps[i].equal(t.from, t.to)) continue; M.trans.push_back(std::move(t));
    }
}
std::shared_ptr<Style> Engine::motionStyle(Node* n, std::shared_ptr<Style> base) {
    auto it = motion_.find(n->id); if (base->animation.empty() && it == motion_.end()) return base; auto& M = motion_[n->id]; auto s = std::make_shared<Style>(*base); auto& ps = props(); double t = now();
    // animaciones @keyframes
    std::vector<Anim> keep; for (auto& a : base->animation) { if (a.name == "none") continue; const std::vector<Keyframe>* kf = nullptr; for (auto& sh : author_) if (auto f = sh.s->keyframes.find(a.name); f != sh.s->keyframes.end()) kf = &f->second; if (!kf || kf->empty()) { warn("@keyframes no encontrado: " + a.name); continue; }
        Anim st{a.name, t}; for (auto& o : M.anims) if (o.name == a.name) st = o; double el = t - st.start - a.delay; if (env_.reducedMotion) el = 1e12; bool before = el < 0; float prog; double it2 = a.dur > 0 ? el / a.dur : INFINITY; st.done = it2 >= a.iter; if (a.paused) { st.start = t; it2 = 0; before = false; st.done = false; }
        if (before && !a.fillBack) { keep.push_back(st); continue; } if (st.done && !a.fillFwd) { keep.push_back(st); continue; }
        double itn; if (before) { itn = 0; prog = 0; } else if (st.done) { double e = std::isinf(a.iter) ? 1 : a.iter; itn = std::max(0.0, std::ceil(e) - 1); prog = float(e - itn); } else { itn = std::floor(it2); prog = float(it2 - itn); } bool rev = a.reverse != (a.alternate && std::fmod(itn, 2) == 1); if (rev) prog = 1 - prog; keep.push_back(st);
        // Cada fotograma clave se calcula sobre el estilo base.
        std::vector<Style> ks; std::vector<std::vector<int>> kp; const Style* par = n->parent && n->parent->style ? n->parent->style.get() : nullptr; ParseCtx c{&env_, par}; c.rootFontSize = rem();
        for (auto& k : *kf) { Style q = *base; std::vector<int> pr; for (auto& d : k.decls) { if (d.prop < 0) continue; Tokens v; if (d.hasVar) { if (!substitute(d.value, base->custom.get(), v, 0)) continue; } else v = d.value; if (d.prop >= 1000) { std::vector<std::pair<int, Tokens>> ex; if (expandShorthand(propName(d.prop), v, ex)) for (auto& e : ex) { applyDecl(q, par, e.first, e.second, c); pr.push_back(e.first); } } else { applyDecl(q, par, d.prop, v, c); pr.push_back(d.prop); } } flatten(q); ks.push_back(std::move(q)); kp.push_back(std::move(pr)); }
        Style bf = *base; flatten(bf); std::set<int> all; for (auto& p : kp) all.insert(p.begin(), p.end());
        for (int p : all) { const Style *A = &bf, *B = &bf; float ta = 0, tb = 1; for (size_t i = 0; i < ks.size(); i++) { if (std::find(kp[i].begin(), kp[i].end(), p) == kp[i].end()) continue; float at = (*kf)[i].at; if (at <= prog) { A = &ks[i]; ta = at; } else { B = &ks[i]; tb = at; break; } } if (A != &bf && B == &bf && ta >= 1) B = A; if (ta == tb) { ps[p].copy(*s, *A); continue; } float u = a.ease.at((prog - ta) / (tb - ta)); if (ps[p].lerp) ps[p].lerp(*s, *A, *B, u); else ps[p].copy(*s, u < .5f ? *A : *B); }
    }
    M.anims = std::move(keep);
    for (auto i = M.trans.begin(); i != M.trans.end();) { double el = t - i->start - i->delay; float u = float(el / i->dur); if (u >= 1) { i = M.trans.erase(i); continue; } ps[i->prop].lerp(*s, i->from, i->to, u <= 0 ? 0 : i->ease.at(u)); ++i; }
    return s;
}
static bool paintProp(int p) { static std::vector<char> v = [] { std::vector<char> r; for (auto& d : props()) { std::string n = d.name; r.push_back(n == "opacity" || n == "transform" || n == "background-color" || n == "background-image" || n == "box-shadow" || n.find("-radius") != std::string::npos || (n.rfind("border-", 0) == 0 && n.find("-color") != std::string::npos)); } return r; }(); return v[p]; }
bool Engine::onlyPaint() const {
    for (auto& m : motion_) { for (auto& t : m.second.trans) if (!paintProp(t.prop)) return false; for (auto& a : m.second.anims) if (!a.done) for (auto& sh : author_) if (auto f = sh.s->keyframes.find(a.name); f != sh.s->keyframes.end()) for (auto& k : f->second) for (auto& d : k.decls) if (d.prop >= 1000 ? strcmp(propName(d.prop), "background") : !paintProp(d.prop)) return false; }
    return true;
}
void Engine::updateStyleOnly() {  // fotograma que solo cambia pintura: no recalcula cascada ni layout
    for (auto& m : motion_) { Node* n = doc.byId(m.first); if (!n || !n->base) continue; n->style = motionStyle(n, n->base); auto it = nodeBox_.find(n); if (it == nodeBox_.end()) continue; Box* b = it->second; b->style = n->style; View& v = viewFor(*b); ViewStyle vs = viewStyle(*b); if (!(vs == v.style)) { v.style = vs; be_.setStyle(v.id, vs); } }
}
void Engine::onFrame(double ms) { eachFrame([&](Engine& e) { e.onFrame(ms); });
    now_ = ms; framePending_ = false; bool wasDirty = dirty_; bool moving = false; for (auto& m : motion_) { if (!m.second.trans.empty()) moving = true; for (auto& a : m.second.anims) if (!a.done) moving = true; }
    if (js_) { std::string e; js_->call("__raf", {now()}, e); if (!e.empty()) jsError(e, "requestAnimationFrame"); js_->runJobs(e); if (!js_) return; wasDirty |= dirty_; }
    if (moving) { if (!wasDirty && onlyPaint()) updateStyleOnly(); else { for (auto& m : motion_) stale(doc.byId(m.first), State); dirty_ = true; } }
    wakeMedia(); flush(); presentCanvases(); recordFrames(); moving = false; for (auto& m : motion_) { if (!m.second.trans.empty()) moving = true; for (auto& a : m.second.anims) if (!a.done) moving = true; } if (moving && !framePending_) { framePending_ = true; be_.requestFrame(); }
}
void Engine::onTimer(uint32_t id) { if (Engine* f = frameOf(id)) { f->onTimer(f->frameOf(id) ? id : id - f->base_); return; } if (!js_) return; std::string e; js_->call("__timer", {(double)id}, e); if (!e.empty()) jsError(e, "setTimeout"); if (js_) { js_->runJobs(e); if (!e.empty()) jsError(e, "promesa"); } }
void Engine::onWake() { eachFrame([](Engine& e) { e.onWake(); }); std::vector<std::function<void()>> q; { std::lock_guard<std::mutex> l(mail_->m); q.swap(mail_->q); } for (auto& f : q) f(); }
void Engine::onResize() { Env e = be_.environment(); bool ua = e.platform != env_.platform || e.systemFontSize != env_.systemFontSize; if (ua || e.scale != env_.scale) measures_.clear(); env_ = e; if (ua) { ua_ = StyleSheet(); ua_.parse(uaStylesheet(env_), true); } indexDirty_ = true; for (auto& v : views_) v.second.styled = false; invalidate(); if (js_) dispatch(nullptr, "resize"); eachFrame([](Engine& f) { f.onResize(); }); }

// ================================================================ imágenes
static bool b64(std::string_view s, std::string& o) { int v = 0, n = 0; for (char c : s) { int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : c == '=' || c == '\n' || c == ' ' ? -2 : -1; if (d == -1) return false; if (d < 0) continue; v = (v << 6 | d) & 0xFFFFFF; if ((n += 6) >= 8) { n -= 8; o += char(v >> n & 255); } } return true; }
bool Engine::size(const std::string& src, float& w, float& h) {
    auto it = images_.find(src); if (it == images_.end()) {
        Blob b; if (src.rfind("blob:", 0) == 0) { if (web_) if (auto s = web_->blobs->get(src)) { b.owner = s; b.data = (const uint8_t*)s->data(); b.size = s->size(); } } else if (src.rfind("data:image/svg+xml", 0) == 0 && src.find(";base64,") == std::string::npos) { auto o = std::make_shared<std::string>(); size_t c = src.find(','); if (web_ && c != std::string::npos && web_->source("data:," + src.substr(c + 1), *o)) { b.data = (const uint8_t*)o->data(); b.size = o->size(); b.owner = o; } } else if (src.rfind("data:", 0) == 0) { size_t c = src.find(','); auto o = std::make_shared<std::string>(); if (c != std::string::npos && src.rfind(";base64", c) != std::string::npos && b64(std::string_view(src).substr(c + 1), *o)) { b.data = (const uint8_t*)o->data(); b.size = o->size(); b.owner = o; } }
        else if (src.find("://") != std::string::npos) warn("imagen remota no cargada: " + src); else if (!res_->read(resolvePath(page_, src), b)) warn("no se encontró la imagen: " + src); it = images_.emplace(src, b).first; }
    if (const Node* v = svgDoc(src)) { float r; svgSize(v, w, h, r); if (w <= 0) w = r > 0 ? 300 : 300; if (h <= 0) h = r > 0 ? w / r : 150; return true; }
    return it->second.data && be_.imageSize(src, it->second, w, h);
}

// ================================================================ cajas -> vistas nativas
static std::string colorKey(const Color& c) { return std::to_string((int)c.kind) + "." + std::to_string((int)c.sys) + "." + std::to_string(c.r << 24 | c.g << 16 | c.b << 8 | c.a); }
static uint64_t keyOf(const Box& b) { return (uint64_t)(b.node ? b.node->id : 0) << 8 | b.part | (uint64_t)b.sub << 40; }
Engine::View& Engine::viewFor(const Box& b) {
    // Las cajas anónimas de tabla no tienen nodo: su identidad es su posición dentro del elemento que las contiene.
    uint64_t k = b.key; if (!k && b.node) k = keyOf(b); if (!k) { uint64_t path = 0; const Box* p = &b; for (; p && !p->node; p = p->parent) path = path * 1021 + p->at + 1; k = 1ull << 62 | (uint64_t)(p ? p->node->id : 0) << 24 | (path & 0xFFFFFF); } auto it = views_.find(k); if (it != views_.end() && it->second.kind != b.viewKind) { dropView(it->second.id); svgs_.erase(it->second.id); be_.destroyView(it->second.id); viewKey_.erase(it->second.id); views_.erase(it); it = views_.end(); }
    if (it == views_.end()) { View v; v.id = nextView_++; v.kind = b.viewKind; v.node = b.node ? b.node->id : 0; be_.createView(v.id, v.kind); viewKey_[v.id] = k; it = views_.emplace(k, std::move(v)).first; }
    return it->second;
}
Engine::View* Engine::viewOf(const Node* n) { auto it = views_.find((uint64_t)n->id << 8); return it == views_.end() ? nullptr : &it->second; }
Box* Engine::boxOf(const Node* n) const { auto it = nodeBox_.find(n); return it == nodeBox_.end() ? nullptr : it->second; }
static void fixStops(std::vector<Gradient>& gs, const Color& cur) {
    for (auto& g : gs) {
        bool sys = false; for (auto& t : g.stops) { if (t.color.kind == Color::Current) t.color = cur; sys |= t.color.kind == Color::System; } if (sys) continue;
        std::vector<std::pair<float, Rgba>> st; for (auto& t : g.stops) st.push_back({t.pos, toRgba(t.color, t.color)}); premultipliedStops(st); g.stops.clear(); auto n = [](float x) { return (int)std::lround(x * 255); }; for (auto& [p, c] : st) g.stops.push_back({Color::rgba(n(c.r), n(c.g), n(c.b), n(c.a)), p});
    }
}
/** El fondo de la ventana es el de html. Si html no tiene, es el de body. */
const Style* Engine::rootBg(const Box& r) const {
    auto has = [](const Style& s) { return !s.background.transparent() || !s.gradient.empty() || !s.bgImage.empty(); }; if (has(*r.style)) return r.style.get();
    for (auto& c : r.kids) if (c->node && c->node->tag == "body" && has(*c->style)) return c->style.get(); return nullptr;
}
ViewStyle Engine::viewStyle(const Box& b) {
    ViewStyle v; const Style& s = *b.style; bool text = b.kind == BoxKind::Text, nat = b.kind == BoxKind::NativeTable || (b.kind == BoxKind::Control && b.control->native);
    if (text) { v.visible = s.visible; v.hitTest = s.pointerEvents; v.cursor = s.cursor; return v; }
    if (!s.clipPath.empty()) v.clipPoly = clipPolygon(s.clipPath, b.w, b.h); v.opacity = s.opacity; v.pixelated = s.pixelated; if (!s.transform.empty()) transformMatrix(s, b.w, b.h, v.transform); v.hitTest = s.pointerEvents; v.cursor = s.cursor; bool leaf = b.kind == BoxKind::Control || b.kind == BoxKind::Replaced || b.kind == BoxKind::NativeTable; if (leaf) v.visible = s.visible;
    if (!nat && s.visible) {
        auto col = [&](Color c) { return c.kind == Color::Current ? s.color : c; }; v.background = col(s.background); v.gradient = s.bgDrawn() && b.kind != BoxKind::Control ? std::vector<Gradient>() : s.gradient; fixStops(v.gradient, s.color); bool row = b.kind == BoxKind::TableRow || b.kind == BoxKind::TableGroup; if (row) v.shadow.clear();
        for (int i = 0; i < 4; i++) { v.borderWidth[i] = b.b[i]; v.borderStyle[i] = b.b[i] > 0 ? s.borderStyle[i] : BorderStyle::None; v.borderColor[i] = b.b[i] > 0 ? col(s.borderColor[i]) : Color(); v.radius[i] = std::max(0.f, s.radius[i].resolveOr(std::min(b.w, b.h), 0)); }
        float f = 1; float r[4] = {v.radius[0], v.radius[1], v.radius[2], v.radius[3]}; auto lim = [&](float a, float c, float len) { if (a + c > len && a + c > 0) f = std::min(f, len / (a + c)); }; lim(r[0], r[1], b.w); lim(r[2], r[3], b.w); lim(r[0], r[3], b.h); lim(r[1], r[2], b.h); for (auto& x : v.radius) x *= f;  // esquinas que se solapan
        v.shadow = s.shadow; for (auto& h : v.shadow) h.color = col(h.color);
        if (s.outlineOn && s.outlineWidth > 0) { Shadow o; bool in = s.outlineOffset + s.outlineWidth <= 0; o.inset = in; o.spread = in ? -s.outlineOffset : s.outlineOffset + s.outlineWidth; o.color = col(s.outlineColor); v.shadow.insert(v.shadow.begin(), o); }  // outline como sombra sin desenfoque
    }
    v.filter = s.filter; v.backdrop = s.backdropFilter; for (auto* l : {&v.filter, &v.backdrop}) for (auto& f : *l) if (f.k == Filter::Drop) if (f.s.color.kind == Color::Current) f.s.color = s.color; v.blend = s.blend; v.isolate = s.isolate;
    v.clip = s.overflowX != Overflow::Visible || s.overflowY != Overflow::Visible; auto sc = [](Overflow o) { return o == Overflow::Auto || o == Overflow::Scroll; }; v.scrollX = sc(s.overflowX) && (b.scrollW > b.w + .5f || s.overflowX == Overflow::Scroll); v.scrollY = sc(s.overflowY) && (b.scrollH > b.h + .5f || s.overflowY == Overflow::Scroll); v.fit = s.objectFit;
    if (b.node && b.part == 0) { v.label = b.node->attrOr("aria-label", b.node->attrOr("alt", b.node->attrOr("title"))); const std::string& t = b.node->tag; v.role = b.node->attrOr("role", t.size() == 2 && t[0] == 'h' && t[1] >= '1' && t[1] <= '6' ? "heading" : t == "img" ? "img" : t == "nav" ? "navigation" : t == "ul" || t == "ol" ? "list" : ""); }
    return v;
}
// Fondo que pinta el núcleo: una vista Canvas detrás del contenido.
ViewId Engine::backdrop(const Box& b, uint32_t gen) {
    uint64_t k = keyOf(b) | 1ull << 47; auto it = views_.find(k); if (it == views_.end()) { View v; v.id = nextView_++; v.kind = ViewKind::Canvas; v.node = b.node->id; be_.createView(v.id, v.kind); viewKey_[v.id] = k; it = views_.emplace(k, std::move(v)).first; } View& v = it->second; v.gen = gen; const Style& s = b.parent ? *b.style : *rootBg(b); Rect fr{0, 0, b.w, b.h}; BgBox q{b.w, b.h, {b.b[0], b.b[1], b.b[2], b.b[3]}, {}};
    if (!b.parent) { fr.w = std::max(env_.width, b.scrollW); fr.h = std::max(env_.height, b.scrollH); q = {fr.w, fr.h, {b.y, fr.w - b.x - b.w, fr.h - b.y - b.h, b.x}, {}}; }  // cubre toda la ventana; la imagen se coloca en la caja de html
    float in[4] = {}; if (!(v.frame == fr)) { v.frame = fr; be_.setFrame(v.id, fr, in); } ViewStyle vs; vs.hitTest = false; if (!v.styled || !(v.style == vs)) { v.style = vs; v.styled = true; be_.setStyle(v.id, vs); }
    std::string key = s.bgImage + "|" + s.bgSize + "|" + s.bgPos + "|" + s.bgRepeat + "|" + colorKey(s.color) + (env_.dark ? "d" : "l"); for (int i = 0; i < 4; i++) { q.radius[i] = !b.parent ? 0 : std::min(s.radius[i].resolveOr(std::min(b.w, b.h), 0), std::min(b.w, b.h) / 2); key += "," + std::to_string(q.radius[i]) + "," + std::to_string(q.pad[i]); } auto& d = svgs_[v.id]; uint64_t h = std::hash<std::string>()(key) | 1; if (d.hash == h && d.w == fr.w && d.h == fr.h) return v.id; ViewId id = v.id; float sc = std::max(1.f, env_.scale); int W = (int)std::ceil(fr.w * sc), H = (int)std::ceil(fr.h * sc); if (W > 8192 || H > 8192) { float f = 8192.f / std::max(W, H); sc *= f; W = (int)(W * f); H = (int)(H * f); } auto sf = be_.createSurface(std::max(1, W), std::max(1, H)); d.hash = h; d.w = fr.w; d.h = fr.h; if (!sf) return id;
    Color cur = s.color; paintBackground(*sf, q, sc, s.bgImage, s.bgSize, s.bgPos, s.bgRepeat, [&](Color c) { if (c.kind == Color::Current) c = cur; if (c.kind == Color::System) c = be_.resolve(c.sys); return toRgba(c, c); }, [&](const std::string& u, float& w, float& h2) { return size(u, w, h2); }, [&](const std::string& u, int w, int h2) { return imageSurface(u, w, h2); }); be_.setSurface(id, sf); return id;
}
/** Desplaza una caja desde JS. overflow: auto y scroll lo hace la vista nativa. overflow: hidden no tiene vista de scroll: el núcleo mueve sus hijos. */
void Engine::scrollBox(Node* n, float x, float y, bool smooth) {
    Box* b = boxOf(n); View* v = viewOf(n); if (!b || !v) return; if (!std::isfinite(x)) x = 0; if (!std::isfinite(y)) y = 0; bool nat = b->viewKind == ViewKind::Scroll; if (!nat && !b->clips()) return;
    float bw = b->parent ? b->b[1] + b->b[3] : 0, bh = b->parent ? b->b[0] + b->b[2] : 0, W = nat ? v->cw + bw : b->scrollW, H = nat ? v->ch + bh : b->scrollH; x = std::clamp(x, 0.f, std::max(0.f, W - v->frame.w)); y = std::clamp(y, 0.f, std::max(0.f, H - v->frame.h));
    float dx = v->sx - x, dy = v->sy - y; if (nat && smooth) { be_.scrollTo(v->id, x, y, true); return; } v->sx = x; v->sy = y;  // el valor se lee enseguida, como en un navegador
    if (nat) { v->fromJs = true; be_.scrollTo(v->id, x, y, false); } if (!dx && !dy) return;  // la vista nativa puede avisar dentro de esta llamada: el estado ya está listo
    if (nat) { if (!sticky_.empty()) restick(true); } else for (ViewId k : v->kids) { uint64_t key = viewKey_[k]; if (key >> 47 & 1) continue; View& c = views_.at(key); c.ox += dx; c.oy += dy; c.frame.x += dx; c.frame.y += dy; be_.setFrame(k, c.frame, c.inset); }
    if (scrolled_.insert(n->id).second) mail_->post([this, id = n->id] { scrolled_.erase(id); if (Node* k = doc.byId(id); k && js_) dispatch(k == doc.root ? nullptr : k, "scroll"); });
}
ViewId Engine::syncBox(Box& b, uint32_t gen, float ox, float oy) {
    if (b.node && b.part == 0) nodeBox_[b.node] = &b; bool isRoot = !b.parent; if (isRoot) b.viewKind = ViewKind::Scroll; View& v0 = viewFor(b); ViewId id = v0.id; v0.gen = gen; if (b.synced && !b.dirty && !isRoot && v0.ox == ox && v0.oy == oy) return id; uint64_t k = viewKey_[id]; b.key = k; b.synced = true; b.last = {b.x, b.y, b.w, b.h}; for (int i = 0; i < 4; i++) b.lastIn[i] = b.b[i] + b.p[i];
    Rect fr{b.x + ox, b.y + oy, b.w, b.h}; v0.ox = ox; v0.oy = oy; float hx = 0, hy = 0; if (b.viewKind != ViewKind::Scroll && (v0.sx || v0.sy)) { v0.sx = hx = b.clips() ? std::clamp(v0.sx, 0.f, std::max(0.f, b.scrollW - b.w)) : 0; v0.sy = hy = b.clips() ? std::clamp(v0.sy, 0.f, std::max(0.f, b.scrollH - b.h)) : 0; }
    float in[4]; for (int i = 0; i < 4; i++) in[i] = b.b[i] + b.p[i]; ViewStyle vs = viewStyle(b); bool toRoot = b.node && b.node->tag == "body" && b.parent && !b.parent->parent && rootBg(*b.parent) == b.style.get();
    if (isRoot) { fr = {0, 0, env_.width, env_.height}; vs.scrollY = b.scrollH > env_.height + .5f; vs.scrollX = b.scrollW > env_.width + .5f; vs.clip = true; if (const Style* r = rootBg(b); r && r != b.style.get()) { vs.background = r->background; if (!r->bgDrawn()) { vs.gradient = r->gradient; fixStops(vs.gradient, r->color); } if (vs.background.kind == Color::Current) vs.background = r->color; }  // el fondo de body cubre la ventana
        if (vs.background.transparent()) vs.background = Color::system(SysColor::Canvas); }
    else if (toRoot) { vs.background = Color(); vs.gradient.clear(); }
    std::vector<ViewId> kids; std::vector<Box*> order; for (auto& c : b.kids) if (!c->placeholderParent) order.push_back(c.get()); for (auto* c : b.abs) if (c->style->position != Position::Fixed) order.push_back(c);
    auto z = [](Box* c) { if (c->kind == BoxKind::Text) return 0.; bool pos = c->style->position != Position::Static; bool zi = c->style->zIndex && (pos || (c->parent && (c->parent->kind == BoxKind::Flex || c->parent->kind == BoxKind::Grid))); if (zi && *c->style->zIndex) return *c->style->zIndex + (*c->style->zIndex > 0 ? .75 : 0.); return pos || zi || c->style->opacity < 1 || !c->style->transform.empty() ? .5 : 0.; };
    std::stable_sort(order.begin(), order.end(), [&](Box* a, Box* c) { double x = z(a), y = z(c); return x != y ? x < y : a->seq < c->seq; }); if (isRoot) { if (const Style* r = rootBg(b); r && r->bgDrawn()) kids.push_back(backdrop(b, gen)); } else if (!toRoot && b.kind != BoxKind::Text && b.kind != BoxKind::Control && b.kind != BoxKind::NativeTable && b.node && b.style->bgDrawn() && b.style->visible && b.w > 0 && b.h > 0) kids.push_back(backdrop(b, gen)); for (auto* c : order) kids.push_back(syncBox(*c, gen, -hx, -hy));
    View& v = views_[k];  // la recursión pudo mover el mapa
    if (!(v.frame == fr) || memcmp(v.inset, in, sizeof in)) { v.frame = fr; memcpy(v.inset, in, sizeof in); be_.setFrame(id, fr, in); }
    if (!v.styled || !(v.style == vs)) { v.style = vs; v.styled = true; be_.setStyle(id, vs); }
    if (b.kind == BoxKind::Text && !(v.text == b.text)) { v.text = b.text; if (id != editing_) be_.setText(id, b.text); }
    if ((b.kind == BoxKind::Control || b.viewKind == ViewKind::Button) && (!v.controlSet || !(*v.control == *b.control))) { *v.control = *b.control; v.controlSet = true; be_.setControl(id, *b.control); }
    if (b.viewKind == ViewKind::Image && v.image != b.image) { v.image = b.image; auto it = images_.find(b.image); be_.setImage(id, b.image, it == images_.end() ? Blob{} : it->second); }
    if (b.viewKind == ViewKind::Video && b.node) if (auto m = media_.find(b.node->id); m != media_.end() && m->second.session) { bool c = b.node->has("controls"); if (m->second.view != id || m->second.controls != c) { m->second.view = id; m->second.controls = c; be_.system(m->second.session, ".view", "{\"id\":" + std::to_string(id) + ",\"controls\":" + (c ? "true" : "false") + "}", "", {}); } }
    if (b.viewKind == ViewKind::Canvas && b.node) {
        float cw = b.w - in[1] - in[3], ch = b.h - in[0] - in[2]; if (b.node->tag == "svg") drawVector(id, b.node, cw, ch, 0); else if (b.node->tag == "img") { if (const Node* d = svgDoc(b.image)) drawVector(id, d, cw, ch, std::hash<std::string>()(b.image)); }
        else if (auto it = canvasOf_.find(b.node->id); it != canvasOf_.end() && !svgs_.count(id)) { svgs_[id].hash = 1; if (auto s = canvas_.surface(it->second)) be_.setSurface(id, s); } else if (!svgs_.count(id)) for (auto& g : gls_) if (g.second.node == b.node->id) { svgs_[id].hash = 1; g.second.gl->resize(g.second.gl->width(), g.second.gl->height()); if (!framePending_) { framePending_ = true; be_.requestFrame(); } }
    }
    if (b.kind == BoxKind::NativeTable && !(*v.table == *b.table)) { *v.table = *b.table; be_.setTable(id, *b.table); }
    if (b.viewKind == ViewKind::Scroll) { float cw = std::max(b.scrollW, fr.w), ch = std::max(b.scrollH, fr.h); if (!vs.scrollX && !isRoot) cw = fr.w; if (!vs.scrollY && !isRoot) ch = fr.h; if (!isRoot) { cw -= b.b[1] + b.b[3]; ch -= b.b[0] + b.b[2]; } if (isRoot) { cw = std::max(b.scrollW + b.x, fr.w); ch = std::max(b.scrollH + b.y, fr.h); if (b.scrollW <= env_.width + .5f) cw = fr.w; if (b.scrollH <= env_.height + .5f) ch = fr.h; } if (cw != v.cw || ch != v.ch) { v.cw = cw; v.ch = ch; float mx = std::max(0.f, cw - fr.w + (isRoot ? 0 : b.b[1] + b.b[3])), my = std::max(0.f, ch - fr.h + (isRoot ? 0 : b.b[0] + b.b[2])); if (v.sx > mx || v.sy > my) { v.sx = std::min(v.sx, mx); v.sy = std::min(v.sy, my); v.fromJs = true; } be_.setContentSize(id, cw, ch); } }
    if (v.kids != kids) { v.kids = kids; be_.setChildren(id, kids); }
    return id;
}
// Libera las cajas que no se conservaron y anota sus vistas: sync destruye las que nadie volvió a usar.
void Engine::dropOld(std::unique_ptr<Box> old) { if (!old) return; std::vector<Box*> q{old.get()}; while (!q.empty()) { Box* b = q.back(); q.pop_back(); if (b->key) { lost_.push_back(b->key); if (!b->part && !b->sub && b->node) if (auto it = nodeBox_.find(b->node); it != nodeBox_.end() && it->second == b) nodeBox_.erase(it); } for (auto& k : b->kids) if (k) q.push_back(k.get()); } }
void Engine::sync() {
    gen_++; std::vector<ViewId> kids; if (boxes_) { kids.push_back(syncBox(*boxes_, gen_)); std::vector<Box*> fx; for (auto* a : boxes_->abs) if (a->style->position == Position::Fixed) fx.push_back(a); std::stable_sort(fx.begin(), fx.end(), [](Box* a, Box* b) { auto k = [](Box* x) { return x->node && x->node->top ? 1e10 + x->node->topSeq * 2. + (x->part ? 0 : 1) : (double)x->style->zIndex.value_or(0); }; return k(a) < k(b); }); for (auto* a : fx) kids.push_back(syncBox(*a, gen_)); }
    if (kids != rootKids_) { rootKids_ = kids; be_.setChildren(0, kids); }
    for (uint64_t k0 : lost_) for (uint64_t k : {k0, (uint64_t)(k0 | 1ull << 47)}) if (auto it = views_.find(k); it != views_.end() && it->second.gen != gen_) { dropView(it->second.id); svgs_.erase(it->second.id); be_.destroyView(it->second.id); viewKey_.erase(it->second.id); views_.erase(it); } lost_.clear();
}
// Guarda el tamaño de los contenedores de @container. true: alguno cambió y hay que repetir la cascada.
bool Engine::measureContainers(const Box& b) {
    bool r = false; if (!containers_) return false; if (b.node && b.part == 0 && b.kind != BoxKind::Text && b.style->containerType) { float w = std::max(0.f, b.w - b.hb()), h = std::max(0.f, b.h - b.vb()); if (std::fabs(b.node->cw - w) > .01f || (b.style->containerType == 2 && std::fabs(b.node->ch - h) > .01f)) { b.node->cw = w; b.node->ch = h; r = true; matchGen_++; /* un @container puede coincidir distinto: la caché de selectores ya no vale */ } } for (auto& k : b.kids) r |= measureContainers(*k); return r;
}
void Engine::flush() {
    if (!dirty_ || inFlush_ || !doc.root) return; inFlush_ = true;
    for (int i = 0; i < (containers_ || i == 0 ? 6 : 2) && dirty_; i++) { dirty_ = false; if (sheetsDirty_ && !fresh_) styleDirty_ = full_ = true; if (parts_ && !styleDirty_ && !indexDirty_) { depth_ = 0; computeParts(doc.root, nullptr); for (auto& l : shares_) l.clear(); if (containers_) styleDirty_ = true; for (auto it = motion_.begin(); it != motion_.end();) it = doc.byId(it->first) && (!it->second.trans.empty() || !it->second.anims.empty()) ? std::next(it) : motion_.erase(it); } else if (parts_) styleDirty_ = true; parts_ = false; if (styleDirty_) computeAll(); else { rebuildSheets(); if (indexDirty_) { index_.build(sheets(), env_); indexGen_++; indexDirty_ = false; } } fresh_ = false; styleDirty_ = false; layOwn_ = std::make_unique<Layout>(be_, env_, *this, measures_); for (Box* b : sticky_) { b->x -= b->stx; b->y -= b->sty; b->stx = b->sty = 0; } sticky_.clear(); auto old = std::move(boxes_); if (!full_ && old) layOwn_->reuse = &nodeBox_; boxes_ = layOwn_->build(doc.root); full_ = false; { std::function<void(Node*)> clr = [&](Node* n) { if (!n->ldirty && !n->ldesc) return; n->ldirty = n->ldesc = false; for (auto* c : n->children) clr(c); if (n->shadow) clr(n->shadow); }; clr(doc.root); } dropOld(std::move(old)); if (boxes_) { layOwn_->run(*boxes_); stick(*boxes_); if (measureContainers(*boxes_)) { styleDirty_ = dirty_ = true; if (i < 4) continue; } } for (auto& w : layOwn_->warnings) warn(w); lost_.insert(lost_.end(), layOwn_->gone.begin(), layOwn_->gone.end()); sync(); }
    inFlush_ = false; presentCanvases(); syncFrames(); be_.didFlush();
    if (watch_ && js_) { std::string e; js_->call("__layout", {}, e); if (!e.empty()) jsError(e, "ResizeObserver"); if (js_) { std::string e2; js_->runJobs(e2); if (!e2.empty()) jsError(e2, "promesa"); } if (dirty_ && !framePending_) { framePending_ = true; be_.requestFrame(); } }
    bool moving = false; for (auto& m : motion_) if (!m.second.trans.empty() || !m.second.anims.empty()) moving = true; if (moving && !framePending_) { framePending_ = true; be_.requestFrame(); }
}
// position: sticky. El sistema mueve el contenido; aquí se corrige la posición de cada caja fija dentro de su contenedor.
void Engine::stick(Box& root) { sticky_.clear(); std::function<void(Box&)> f = [&](Box& b) { if (b.kind != BoxKind::Text && b.style && b.style->position == Position::Sticky && b.node) sticky_.push_back(&b); for (auto& c : b.kids) f(*c); }; f(root); if (sticky_.empty()) return; restick(false); for (Box* b : sticky_) if (!(b->last == Rect{b->x, b->y, b->w, b->h})) { b->dirty = true; for (Box* p = b->parent; p; p = p->parent) p->dirty = true; for (Box* p = b->owner(); p; p = p->owner()) p->dirty = true; } }
void Engine::restick(bool apply) {
    for (Box* b : sticky_) {
        b->x -= b->stx; b->y -= b->sty; b->stx = b->sty = 0; Box* s = b->parent; float px = 0, py = 0; bool first = true; Box* cb = b->parent; for (; s; s = s->parent) { if (s->viewKind == ViewKind::Scroll || !s->parent) break; px += s->x; py += s->y; first = false; } (void)first; if (!s || !cb) continue; auto it = views_.find(keyOf(*s)); if (it == views_.end()) { for (auto& v : views_) if (v.second.kind == ViewKind::Scroll && s->node && v.second.node == s->node->id) { it = views_.find(v.first); break; } } float sx = it == views_.end() ? 0 : it->second.sx, sy = it == views_.end() ? 0 : it->second.sy; const Style& st = *b->style; float x = px + b->x, y = py + b->y, nx = x, ny = y; float W = s->parent ? s->w - s->b[1] - s->b[3] : env_.width, H = s->parent ? s->h - s->b[0] - s->b[2] : env_.height; float ox = s->parent ? s->b[3] : 0, oy = s->parent ? s->b[0] : 0;
        if (!st.inset[2].isAuto()) ny = std::min(ny, oy + sy + H - st.inset[2].resolve(H) - b->h); if (!st.inset[0].isAuto()) ny = std::max(ny, oy + sy + st.inset[0].resolve(H)); if (!st.inset[1].isAuto()) nx = std::min(nx, ox + sx + W - st.inset[1].resolve(W) - b->w); if (!st.inset[3].isAuto()) nx = std::max(nx, ox + sx + st.inset[3].resolve(W)); float cx = cb == s ? 0 : px, cy = cb == s ? 0 : py; float CW = cb == s ? std::max(cb->w, cb->scrollW) : cb->w, CH = cb == s ? std::max(cb->h, cb->scrollH) : cb->h; if (ny > y) ny = std::max(y, std::min(ny, cy + CH - cb->b[2] - cb->p[2] - b->m[2] - b->h)); else if (ny < y) ny = std::min(y, std::max(ny, cy + cb->b[0] + cb->p[0])); if (nx > x) nx = std::max(x, std::min(nx, cx + CW - cb->b[1] - cb->p[1] - b->w)); else if (nx < x) nx = std::min(x, std::max(nx, cx + cb->b[3] + cb->p[3]));
        b->stx = nx - x; b->sty = ny - y; b->x += b->stx; b->y += b->sty; if (!apply) continue; auto v = views_.find(keyOf(*b)); if (v != views_.end() && (v->second.frame.x != b->x + v->second.ox || v->second.frame.y != b->y + v->second.oy)) { v->second.frame.x = b->x + v->second.ox; v->second.frame.y = b->y + v->second.oy; be_.setFrame(v->second.id, v->second.frame, v->second.inset); }
    }
}
void Engine::absRect(const Box* b, Rect& r) const { r = {0, 0, b->w, b->h}; bool first = true; for (; b; b = b->parent) { r.x += b->x; r.y += b->y; if (!first && (b->viewKind == ViewKind::Scroll || b->clips())) if (auto it = views_.find(keyOf(*b)); it != views_.end()) { r.x -= it->second.sx; r.y -= it->second.sy; } if (b->placeholderParent && b->style->position == Position::Fixed) break; first = false; } }

// ================================================================ eventos
Node* Engine::nodeAt(ViewId v, float x, float y) {
    auto it = viewKey_.find(v); if (it == viewKey_.end()) return nullptr; View& w = views_[it->second]; Node* n = doc.byId(w.node); if (w.kind == ViewKind::Text) { int r = be_.hitText(v, x, y); if (r >= 0 && r < (int)w.text.runs.size()) if (Node* k = doc.byId(w.text.runs[r].node)) return k; } return n;
}
void Engine::setChain(Node*& cur, Node* n, bool Node::*flag) { if (cur == n) return; bool use = flag == &Node::hover ? index_.usesHover : index_.usesActive; std::vector<Node*> a, b; for (auto* k = cur; k; k = k->flat()) { k->*flag = false; a.push_back(k); } cur = n; for (auto* k = n; k; k = k->flat()) { k->*flag = true; b.push_back(k); } if (!use) return; for (auto* k : a) if (!(k->*flag)) stale(k, State); for (auto* k : b) if (std::find(a.begin(), a.end(), k) == a.end()) stale(k, State); }
bool Engine::onPointer(const char* type, ViewId v, float x, float y, float wx, float wy, int button, PointerInfo pi) {
    if (!frames_.m.empty()) { Engine* f = frameOf(v); uint32_t now = f ? f->frameNode_ : 0; float ox, oy; if (hoverFrame_ && hoverFrame_ != now) if (Engine* old = frameAt(doc.byId(hoverFrame_))) old->onPointer("leave", 0, 0, 0, 0, 0, 0, pi); hoverFrame_ = now; if (f) { frameOrigin(*f, ox, oy); if (!strcmp(type, "down")) { if (Node* n = doc.byId(now)) setFocus(n, true); } else if (!strcmp(type, "move")) if (Node* n = doc.byId(now)) setChain(hover_, n, &Node::hover); bool r = f->onPointer(type, v, x, y, wx - ox, wy - oy, button, pi); f->flush(); return r; } }
    Node* n = v ? nodeAt(v, x, y) : nullptr; std::string t = type; keyNav_ = false; auto send = [&](Node* k) -> bool { if (!js_) return true; std::string e; JsVal r = js_->call("__pointer", {t, (double)(k ? k->id : 0), (double)wx, (double)wy, (double)button, (double)pi.buttons, (double)pi.id, (double)pi.kind, (double)pi.mods, (double)pi.pressure, (double)pi.clicks}, e); if (!e.empty()) jsError(e, type); std::string e2; if (js_) js_->runJobs(e2); if (!e2.empty()) jsError(e2, "promesa"); auto* b = std::get_if<bool>(&r); return !b || *b; };
    if (t == "move" || t == "leave") { if (t == "leave") n = nullptr; if (pi.kind == 0) setChain(hover_, n, &Node::hover); return !send(n); } uint32_t id = n ? n->id : 0;
    if (t == "down") { if (!n) return false; if (button == 0) setChain(active_, n, &Node::active); down_[pi.id] = id; bool ok = send(n); n = doc.byId(id); if (!n || !ok) return !ok; if (pi.kind != 1) pointerFocus(n); return false; }
    if (t == "up" || t == "cancel") {
        // Con captura, el clic es del elemento que capturó el puntero.
        std::string e; uint32_t cap = 0; if (js_) { JsVal r = js_->call("__captured", {(double)pi.id}, e); if (auto* d = std::get_if<double>(&r)) cap = (uint32_t)*d; } bool ok = send(n); setChain(active_, nullptr, &Node::active); auto it = down_.find(pi.id); Node* d = it == down_.end() ? nullptr : doc.byId(it->second); if (it != down_.end()) down_.erase(it); n = doc.byId(cap ? cap : id); if (cap && n && d && n->contains(d)) d = n; if (t == "cancel" || pi.clicks == 0 || !d || !n || button != 0) return !ok; if (pi.kind == 1 && !ok) return true;
        if (pi.kind == 1) { uint32_t ci = n->id, di = d->id; pointerFocus(d); n = doc.byId(ci); d = doc.byId(di); if (!n || !d) return false; }  // con el dedo, el foco cambia al soltar: un desplazamiento no lo quita
        Node* c = n; while (c && !c->holds(d)) c = c->flat(); if (!c) return false; Box* b = boxOf(c); for (Node* k = c; k; k = k->flat()) if (Box* q = boxOf(k); q && (q->kind == BoxKind::Control || q->viewKind == ViewKind::Button)) b = q; if (b && (b->kind == BoxKind::Control || b->viewKind == ViewKind::Button)) return false;  // el clic de un control lo envía el control
        char js[200]; snprintf(js, sizeof js, "{\"clientX\":%g,\"clientY\":%g,\"button\":0,\"detail\":%d,\"pointerId\":%d,\"pointerType\":\"%s\"}", wx, wy, pi.clicks, pi.id, pi.kind == 1 ? "touch" : pi.kind == 2 ? "pen" : "mouse"); uint32_t cid = c->id; bool go = !js_ || dispatch(c, "click", js); c = doc.byId(cid); if (js_ && c && pi.clicks == 2) dispatch(c, "dblclick", js); c = doc.byId(cid); if (go && c) activate(c); return true; }
    return n ? !send(n) : false;
}
bool Engine::onWheel(ViewId v, float x, float y, float wx, float wy, float dx, float dy, int mods) { if (Engine* f = frameOf(v)) { float ox, oy; frameOrigin(*f, ox, oy); return f->onWheel(v, x, y, wx - ox, wy - oy, dx, dy, mods); } Node* n = v ? nodeAt(v, x, y) : nullptr; if (!js_) return false; std::string e; JsVal r = js_->call("__wheel", {(double)(n ? n->id : 0), (double)wx, (double)wy, (double)dx, (double)dy, (double)mods}, e); if (!e.empty()) jsError(e, "wheel"); std::string e2; if (js_) js_->runJobs(e2); auto* b = std::get_if<bool>(&r); return b && !*b; }
int Engine::touchMode(ViewId v) {
    if (Engine* f = frameOf(v)) return f->touchMode(v); int m = 0; auto sc = [](Overflow o) { return o == Overflow::Auto || o == Overflow::Scroll; };
    for (Node* n = nodeOf(v); n; n = n->flat()) {
        if (!n->style) continue; if (int t = n->style->touchAction) { if (t == 1) return 1; m = m && m != t ? 1 : t; }
        if (sc(n->style->overflowX) || sc(n->style->overflowY)) break;  // como en Chromium: lo que limitan los padres de un contenedor con scroll no impide desplazarlo
    }
    return m;
}
void Engine::onVisibility(bool on) { eachFrame([&](Engine& e) { e.onVisibility(on); }); if (js_) dispatch(nullptr, "visibilitychange", on ? "{\"hidden\":false}" : "{\"hidden\":true}"); }
bool Engine::back() { if (histPos_ <= 0) return false; std::string h = history_[--histPos_]; load(h); flush(); return true; }
void Engine::onPress(ViewId v, bool down) { if (Engine* f = frameOf(v)) { f->onPress(v, down); return; } setChain(active_, down ? nodeOf(v) : nullptr, &Node::active); if (js_ && down) if (Node* n = nodeOf(v)) dispatch(n, "mousedown"); if (js_ && !down) if (Node* n = nodeOf(v)) dispatch(n, "mouseup"); flush(); }
void Engine::activate(Node* n) {  // acción predeterminada de un clic
    for (; n; n = n->flat()) {
        if (n->inputType() == "color") { if (!n->disabled()) { flush(); View* v = viewOf(n); be_.pickColor(v ? v->id : 0, n->value.empty() ? "#000000" : n->value, [this, m = mail_, id = n->id](std::string hex, bool done) { m->post([this, id, hex, done] { Node* k = doc.byId(id); if (!k) return; bool ch = k->value != hex; k->value = hex; k->dirtyValue = true; invalidate(); if (js_ && ch) dispatch(k, "input"); if (js_ && done && (k = doc.byId(id))) dispatch(k, "change"); flush(); }); }); } return; }
        if (n->tag == "a" && n->has("href")) { navigate(n->attrOr("href")); return; }
        if (n->tag == "summary" && n->parent && n->parent->tag == "details") { Node* d = n->parent; if (d->has("open")) d->removeAttr("open"); else d->setAttr("open", ""); invalidate(); if (js_) dispatch(d, "toggle"); return; }
        if (n->tag == "label") { Node* t = nullptr; std::string f = n->attrOr("for"); Document::each(f.empty() ? n : doc.root, [&](Node* k) { if (t || k->isText) return; if (f.empty() ? (k->tag == "input" || k->tag == "select" || k->tag == "textarea" || k->tag == "button") : k->attrOr("id") == f) t = k; }); if (!t || t->disabled()) return; std::string ty = t->inputType(); if (ty == "checkbox" || ty == "radio") { if (ty == "radio" && t->checked) return; t->checked = ty == "radio" ? true : !t->checked; t->dirtyChecked = true; if (ty == "radio") toggleRadio(t); invalidate(); if (js_) { dispatch(t, "click"); dispatch(t, "input"); dispatch(t, "change"); } } else setFocus(t, false); return; }
        if (n->tag == "button" || (n->tag == "input" && (n->inputType() == "submit" || n->inputType() == "reset"))) { if (n->disabled()) return; std::string ty = lower(n->attrOr("type", "submit")); Node* f = n->parent; while (f && f->tag != "form") f = f->parent; if (!f || ty == "button") return;
            if (ty == "reset") { Document::each(f, [](Node* k) { k->dirtyValue = k->dirtyChecked = false; }); initForms(f); invalidate(); if (js_) dispatch(f, "reset"); } else if (js_) dispatch(f, "submit", "{\"submitter\":" + std::to_string(n->id) + "}"); return; }
    }
}
void Engine::toggleRadio(Node* n) { std::string nm = n->attrOr("name"); Node* f = n; while (f->parent && f->tag != "form") f = f->parent; if (!nm.empty()) Document::each(f, [&](Node* k) { if (k != n && k->inputType() == "radio" && k->attrOr("name") == nm) { k->checked = false; k->dirtyChecked = true; } }); }
Engine::View* Engine::focusView(Node* n) { if (editable(n)) if (auto it = views_.find((uint64_t)n->id << 8 | 3); it != views_.end()) return &it->second; return viewOf(n); }
/** Foco por clic, como en los navegadores: lo toma el ancestro enfocable más cercano, y si no hay, se quita. */
void Engine::pointerFocus(Node* n) {
    Node* f = n; for (; f; f = f->parent) {
        if (f->isText || f->disabled()) continue; const std::string& t = f->tag; if (t == "label") return;  // el clic en la etiqueta pasa el foco a su control
        std::string ty = t == "input" ? f->inputType() : ""; if (t == "textarea" || t == "select" || (t == "input" && ty != "button" && ty != "submit" && ty != "reset" && ty != "checkbox" && ty != "radio" && ty != "range" && ty != "color" && ty != "file")) return;  // el control nativo toma el foco solo y avisa
        if (t == "button" || t == "input") { setFocus(f, false, false); return; } if (f->has("tabindex") || editable(f) || t == "summary" || (t == "a" && f->has("href"))) break;
    }
    setFocus(f, false);
}
/** «change» de un campo de texto: solo si el valor cambió desde que tomó el foco o desde el último «change». */
void Engine::commitText(Node* n) { View* v = viewOf(n); const std::string& now = v ? v->control->text : n->value; auto it = committed_.find(n->id); if (it != committed_.end() && it->second == now) return; committed_[n->id] = now; if (js_) dispatch(n, "change"); }
static bool textual(const Node* n) { if (n->tag == "textarea") return true; if (n->tag != "input") return false; std::string t = n->inputType(); return t != "button" && t != "submit" && t != "reset" && t != "checkbox" && t != "radio" && t != "range" && t != "color" && t != "file"; }
void Engine::setFocus(Node* n, bool fromNative, bool nativeToo) {
    if (focus_ == n) return; if (focus_ && !fromNative && textual(focus_)) { uint32_t id = n ? n->id : 0, o = focus_->id; commitText(focus_); if (id && !(n = doc.byId(id))) return; if (focus_ == n || (focus_ && focus_->id != o)) return; }
    if (n && textual(n)) { View* v = viewOf(n); committed_[n->id] = v ? v->control->text : n->value; }
    Node* old = focus_; if (old) { old->focus = false; if (!fromNative) if (View* v = focusView(old)) be_.focus(v->id, false); } focus_ = n; if (n) { n->focus = true; n->focusVisible = keyNav_ || n->tag == "input" || n->tag == "textarea" || editable(n); if (!fromNative && nativeToo) { flush(); if (View* v = focusView(n)) be_.focus(v->id, true); } }
    if (index_.usesWithin) invalidate(); else if (index_.usesFocus) { if (old) stale(old, State); if (n) stale(n, State); } if (js_) { if (old && doc.byId(old->id)) { dispatch(old, "blur"); dispatch(old, "focusout"); } if (n && focus_ == n) { dispatch(n, "focus"); dispatch(n, "focusin"); } }
}
void Engine::onAction(ViewId v, Action a, const std::string& s, double num) { if (Engine* f = frameOf(v)) { if (a == Action::Focus) setFocus(doc.byId(f->frameNode_), true); f->onAction(v, a, s, num); return; }
    auto it = viewKey_.find(v); if (it == viewKey_.end()) return; View& w = views_[it->second]; Node* n = doc.byId(w.node); if (!n) return; auto ev = [&](const char* t) { return !js_ || dispatch(n, t, strcmp(t, "click") ? "{}" : "{\"detail\":1}"); };
    // La vista nativa ya muestra el valor nuevo: se copia al estado enviado para no reescribirla (movería el cursor de texto).
    switch (a) {
        case Action::Scroll: { size_t c = s.find(','); float x = strtof(s.c_str(), nullptr), y = c == std::string::npos ? 0 : strtof(s.c_str() + c + 1, nullptr); if (w.fromJs && std::fabs(x - w.sx) < 1 && std::fabs(y - w.sy) < 1) return; w.fromJs = false; w.sx = x; w.sy = y; if (!sticky_.empty() && boxes_ && !dirty_) restick(true); if (js_) dispatch(n == doc.root ? nullptr : n, "scroll"); return; }
        case Action::Click: if (n->disabled()) return; if (ev("click")) activate(n); break;
        case Action::Input: n->value = s; n->dirtyValue = true; w.control->text = s; { uint32_t id = n->id; stale(n, Attr); ev("input"); stale(doc.byId(id), Attr); } break;
        case Action::Change: if (textual(n)) commitText(n); else ev("change"); break;
        case Action::Toggle: { bool on = num != 0; std::string ty = n->inputType(); if (ty == "radio" && !on) { w.controlSet = false; invalidate(); return; } bool prev = n->checked; n->checked = on; n->dirtyChecked = true; w.control->checked = on; if (ty == "radio") toggleRadio(n); if (!ev("click")) { n->checked = prev; w.controlSet = false; } else { ev("input"); ev("change"); } invalidate(); break; }
        case Action::Select: selectOption(n, (int)num); n->dirtyValue = true; w.control->selected = (int)num; ev("input"); ev("change"); invalidate(); break;
        case Action::Slide: { char b[32]; snprintf(b, sizeof b, "%g", num); n->value = b; n->dirtyValue = true; w.control->value = (float)num; uint32_t id = n->id; ev("input"); stale(doc.byId(id), Attr); break; }
        case Action::Submit: { uint32_t id = n->id; if (textual(n)) commitText(n); if (!(n = doc.byId(id))) return; Node* f = n->parent; while (f && f->tag != "form") f = f->parent; if (f && js_) dispatch(f, "submit"); break; }
        case Action::Focus: setFocus(n, true); break; case Action::Blur: if (focus_ == n) setFocus(nullptr, true); break;
        case Action::TableRow: if ((int)num >= 0 && (int)num < (int)w.table->rowNodes.size()) if (Node* r = doc.byId(w.table->rowNodes[(int)num])) if (js_) dispatch(r, "click"); break;
    }
}
bool Engine::onKey(const char* type, const std::string& key, int m) { if (Engine* f = frameAt(focus_)) return f->onKey(type, key, m);
    if (key == "Tab") keyNav_ = true; Node* n = focus_ ? focus_ : doc.find("body"); if (!js_ || !n) return false; std::string j = "{\"key\":" + Json::quote(key) + ",\"shiftKey\":" + (m & 1 ? "true" : "false") + ",\"ctrlKey\":" + (m & 2 ? "true" : "false") + ",\"altKey\":" + (m & 4 ? "true" : "false") + ",\"metaKey\":" + (m & 8 ? "true" : "false") + "}";
    bool ok = dispatch(n, type, j); if (ok && !strcmp(type, "keydown") && (key == "Enter" || key == " ") && focus_ && (focus_->tag == "a" || focus_->tag == "summary" || focus_->has("tabindex")) && !viewOf(focus_)) activate(focus_);
    if (ok && !strcmp(type, "keydown") && focus_ && editable(focus_) && lower(focus_->attrOr("contenteditable")) != "plaintext-only" && (m & (env_.platform == Platform::MacOS || env_.platform == Platform::IOS ? 8 : 2)) && !(m & 4)) { std::string k = lower(key); const char* c = k == "b" ? "bold" : k == "i" ? "italic" : k == "u" ? "underline" : nullptr; if (c) { std::string e; js_->call("__command", {std::string(c)}, e); if (!e.empty()) jsError(e, c); flush(); return true; } }
    return !ok;
}
void Engine::onDialog(uint32_t token, const std::vector<std::string>& paths) { if (Engine* f = frameOf(token)) { f->onDialog(f->frameOf(token) ? token : token - f->base_, paths); return; } std::string j = "["; for (auto& p : paths) { picked_.insert(p); j += (j.size() > 1 ? "," : "") + Json::quote(p); } j += "]"; if (js_) { std::string e; js_->call("__settle", {(double)token, true, j}, e); if (!e.empty()) jsError(e, "diálogo"); js_->runJobs(e); } }
void Engine::onMenu(const std::string& id) { if (js_) { std::string e; js_->call("__menu", {id}, e); if (!e.empty()) jsError(e, "menú"); if (js_) js_->runJobs(e); } }
void Engine::jsError(const std::string& e, const std::string& where) { be_.log("error", "[js] " + where + ": " + e); }
bool Engine::dispatch(Node* n, const char* type, const std::string& json) {
    if (!js_) return true; std::string e; JsVal r = js_->call("__dispatch", {(double)(n ? n->id : 0), std::string(type), json}, e); if (!e.empty()) jsError(e, type); std::string e2; if (js_) js_->runJobs(e2); if (!e2.empty()) jsError(e2, "promesa"); auto* b = std::get_if<bool>(&r); return !b || *b;
}
void Engine::navigate(const std::string& href, bool push) {
    if (parent_ && href.rfind("http", 0) == 0) { std::vector<JsVal> a{href}; JsVal o; frameOp("frame.nav", a, o); return; }
    if (href.empty()) return; if (href[0] == '#') { std::string id = href.substr(1); Document::each(doc.root, [&](Node* n) { if (!n->isText && n->attrOr("id") == id) { flush(); if (Box* b = boxOf(n)) { Rect r; absRect(b, r); auto& v = views_[keyOf(*boxes_)]; be_.scrollTo(v.id, 0, r.y + v.sy, true); } } }); return; }
    if (href.rfind("javascript:", 0) == 0) { std::string o; eval(href.substr(11), o); return; } size_t c = href.find(':'); if (c != std::string::npos && c < href.find('/') + 1 && href.find('.') > c) { be_.openUrl(href); return; }
    std::string p = resolvePath(page_, href); if (push) { if (histPos_ < 0) { history_ = {page_}; histPos_ = 0; } history_.resize(histPos_ + 1); history_.push_back(p); histPos_++; } mail_->post([this, p] { load(p); flush(); });
}
// Olvida las referencias a un subárbol antes de liberarlo o separarlo.
void Engine::forget(Node* sub) { Document::each(sub, [&](Node* k) { if (k == hover_) hover_ = nullptr; if (k == active_) active_ = nullptr; if (k == focus_) { focus_ = nullptr; k->focus = false; } committed_.erase(k->id); k->hover = k->active = false; motion_.erase(k->id); nodeBox_.erase(k); k->base = k->style = k->before = k->after = nullptr; }); }
bool Engine::eval(const std::string& src, std::string& out) { if (!js_ && runScripts && doc.root) runPageScripts(true); if (!js_) return false; std::string e; bool ok = js_->eval(src, "eval", false, e); std::string e2; js_->runJobs(e2); out = e.empty() ? e2 : e; return ok && out.empty(); }
void Engine::runPageScripts(bool force) {
    // Una página sin scripts ni elementos que dependan de ellos no crea el motor de JS.
    if (!force) { bool need = false; static const std::set<std::string> tags{"script", "iframe", "video", "audio", "canvas", "dialog", "form"}; Document::each(doc.root, [&](Node* n) { if (need || n->isText) return; need = tags.count(n->tag) > 0; for (auto& a : n->attrs) need |= a.first.rfind("on", 0) == 0 || a.first == "contenteditable" || a.first.rfind("popover", 0) == 0; }); if (!need) return; }
    std::vector<Node*> now, later; Document::each(doc.root, [&](Node* n) { if (n->tag != "script") return; std::string t = lower(n->attrOr("type")); if (!t.empty() && t != "module" && t.find("javascript") == std::string::npos) return; (t == "module" || (n->has("defer") && n->has("src")) ? later : now).push_back(n); });
    js_ = makeJsEngine(man_.js, [this](const std::string& op, std::vector<JsVal>& a) { return host(op, a); }, [this](const std::string& p, std::string& src) { bool ok; src = res_->text(p, &ok); return ok; });
    if (!js_) { be_.log("error", "motor de JS no disponible: " + man_.js + " (disponibles: " + jsEnginesAvailable() + ")"); return; }
    std::string e; for (auto [src, len, name] : {std::tuple{kCommonJs, kCommonJsLen, "w2n:common"}, {kRuntimeJs, kRuntimeJsLen, "w2n:runtime"}, {kMediaJs, kMediaJsLen, "w2n:media"}}) if (!js_->eval(std::string(src, len), name, false, e)) { jsError(e, name); return; } now.insert(now.end(), later.begin(), later.end());
    { std::string ids = "["; std::set<std::string> seen; Document::each(doc.root, [&](Node* n) { if (n->isText) return; std::string id = n->attrOr("id"); if (!id.empty() && seen.insert(id).second) ids += (ids.size() > 1 ? "," : "") + Json::quote(id); }); std::string e; js_->call("__named", {ids + "]"}, e); }  // window.miId: los navegadores exponen los elementos con id
    std::vector<std::pair<std::string, std::string>> src; std::vector<bool> mod; for (auto* n : now) { std::string f = n->attrOr("src"), code; if (!f.empty()) { if (f.find("://") != std::string::npos || f.rfind("//", 0) == 0) { be_.log("error", "[js] script remoto bloqueado: " + f); continue; } f = resolvePath(page_, f); bool ok; code = res_->text(f, &ok); if (!ok) { be_.log("error", "[js] no se encontró: " + f); continue; } } else { code = n->textContent(); f = page_ + "#script" + std::to_string(src.size() + 1); } src.push_back({f, code}); mod.push_back(lower(n->attrOr("type")) == "module"); }
    for (size_t i = 0; i < src.size(); i++) { std::string er; if (!js_->eval(src[i].second, src[i].first, mod[i], er) || !er.empty()) jsError(er, src[i].first); std::string e3; js_->runJobs(e3); if (!e3.empty()) jsError(e3, "promesa"); }
    dispatch(nullptr, "DOMContentLoaded"); dispatch(nullptr, "load");
}
}  // namespace w2n
