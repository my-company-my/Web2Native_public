// Web2Native — hojas de estilo, selectores, media queries e índice de reglas.
#include "dom.h"
#include <algorithm>
#include <map>
#include <set>
#include <cstring>

namespace w2n {
static const Token kNone;
struct TS {  // recorrido de tokens
    const Token *p, *e;
    const Token& cur() const { return p < e ? *p : kNone; }
    bool end() const { return p >= e; }
    bool ws() { bool w = false; while (p < e && p->is(Tok::WS)) { p++; w = true; } return w; }
    // Devuelve el final del bloque que abre el token actual y deja p después del cierre.
    std::pair<const Token*, const Token*> block() {
        const Token* a = ++p; int d = 1;
        for (; p < e; p++) {
            if (p->is(Tok::Func) || p->is(Tok::LParen) || p->is(Tok::LBracket) || p->is(Tok::LBrace)) d++;
            else if ((p->is(Tok::RParen) || p->is(Tok::RBracket) || p->is(Tok::RBrace)) && --d == 0) break;
        }
        auto r = std::make_pair(a, p); if (p < e) p++; return r;
    }
};

// ================================================================ selectores
static bool parseNth(TS q, Simple& s) {
    std::string t; const Token* of = nullptr;
    for (; !q.end(); q.p++) { if (q.p->ident("of")) { of = q.p + 1; break; } if (q.p->is(Tok::WS)) continue; if (q.p->is(Tok::Num) && (q.p->flags & 2) && q.p->num >= 0) t += "+"; t += tokensToString({*q.p}); }
    if (of) return false;
    t = lower(t); if (t == "odd") { s.a = 2; s.b = 1; return true; } if (t == "even") { s.a = 2; s.b = 0; return true; }
    size_t n = t.find('n'); try {
        if (n == std::string::npos) { s.a = 0; size_t u; s.b = std::stoi(t, &u); return u == t.size(); }
        std::string a = t.substr(0, n), b = t.substr(n + 1); s.a = a.empty() || a == "+" ? 1 : a == "-" ? -1 : std::stoi(a); s.b = b.empty() ? 0 : std::stoi(b); return true;
    } catch (...) { return false; }
}
static bool parseCompound(TS& q, Compound& c, Selector& sel) {
    bool any = false;
    auto add = [&](Simple::K k, std::string n = "") -> Simple& { c.parts.push_back({k}); c.parts.back().name = std::move(n); any = true; return c.parts.back(); };
    if (q.cur().is(Tok::Ident)) { add(Simple::Tag, lower(q.cur().s)); sel.spec += 1; q.p++; }
    else if (q.cur().delim('*')) { any = true; q.p++; }
    for (; !q.end();) {
        const Token& t = q.cur();
        if (t.is(Tok::Hash)) { add(Simple::Id, t.s); sel.spec += 1 << 20; q.p++; }
        else if (t.delim('.')) { q.p++; if (!q.cur().is(Tok::Ident)) return false; add(Simple::Class, q.cur().s); sel.spec += 1 << 10; q.p++; }
        else if (t.delim('&')) return false;
        else if (t.is(Tok::LBracket)) {
            auto [a, b] = q.block(); TS k{a, b}; k.ws(); if (!k.cur().is(Tok::Ident)) return false; auto& s = add(Simple::Attr, lower(k.cur().s)); k.p++; k.ws(); sel.spec += 1 << 10;
            if (!k.end()) {
                if (k.cur().delim('=')) s.op = '='; else { if (!k.cur().is(Tok::Delim)) return false; s.op = k.cur().s[0]; k.p++; if (!k.cur().delim('=')) return false; }
                k.p++; k.ws(); if (!k.cur().is(Tok::Ident) && !k.cur().is(Tok::String)) return false; s.value = k.cur().s; k.p++; k.ws(); if (k.cur().ident("i")) { s.ci = true; k.p++; }
            }
        } else if (t.is(Tok::Colon)) {
            q.p++; bool el = false; if (q.cur().is(Tok::Colon)) { el = true; q.p++; }
            const Token n = q.cur(); std::string s = lower(n.s);
            if (n.is(Tok::Ident)) {
                q.p++;
                if (el && (s == "slotted" || s == "part")) return false;
                if (s == "before" || s == "after") { sel.pseudo = s == "before" ? PseudoEl::Before : PseudoEl::After; sel.spec += 1; any = true; continue; }
                if (el) { sel.pseudo = s == "placeholder" ? PseudoEl::Placeholder : s == "selection" ? PseudoEl::Selection : s == "backdrop" ? PseudoEl::Backdrop : PseudoEl::Unsupported; sel.spec += 1; any = true; continue; }
                static const std::unordered_map<std::string, Simple::K> m = {{"hover", Simple::Hover}, {"active", Simple::Active}, {"focus", Simple::Focus}, {"focus-visible", Simple::FocusVisible}, {"focus-within", Simple::FocusWithin}, {"checked", Simple::Checked},
                    {"disabled", Simple::Disabled}, {"enabled", Simple::Enabled}, {"root", Simple::Root}, {"host", Simple::Host}, {"defined", Simple::Defined}, {"open", Simple::Open}, {"valid", Simple::Valid}, {"invalid", Simple::Invalid}, {"user-invalid", Simple::Never}, {"scope", Simple::Host}, {"-moz-focusring", Simple::Never}, {"-moz-ui-invalid", Simple::Never}, {"autofill", Simple::Never}, {"fullscreen", Simple::Never}, {"modal", Simple::Modal}, {"popover-open", Simple::PopoverOpen}, {"empty", Simple::Empty}, {"link", Simple::Link}, {"any-link", Simple::Link}, {"visited", Simple::Never}, {"target", Simple::Never}, {"placeholder-shown", Simple::PlaceholderShown},
                    {"required", Simple::Required}, {"optional", Simple::Optional}, {"read-only", Simple::ReadOnly}, {"indeterminate", Simple::Indeterminate}};
                sel.spec += 1 << 10;
                if (auto it = m.find(s); it != m.end()) { add(it->second); if (it->second == Simple::Host) sel.special |= 1; }
                else if (s == "first-child") { auto& x = add(Simple::Nth); x.b = 1; } else if (s == "last-child") { auto& x = add(Simple::NthLast); x.b = 1; }
                else if (s == "only-child") { add(Simple::Nth).b = 1; add(Simple::NthLast).b = 1; }
                else if (s == "first-of-type") add(Simple::NthType).b = 1; else if (s == "last-of-type") add(Simple::NthLastType).b = 1;
                else if (s == "only-of-type") { add(Simple::NthType).b = 1; add(Simple::NthLastType).b = 1; }
                else return false;
            } else if (n.is(Tok::Func)) {
                auto [a, b] = q.block();
                if (s.rfind("nth-", 0) == 0) { auto& x = add(s == "nth-child" ? Simple::Nth : s == "nth-last-child" ? Simple::NthLast : s == "nth-of-type" ? Simple::NthType : Simple::NthLastType); sel.spec += 1 << 10; if (!parseNth({a, b}, x)) return false; }
                else if (s == "not" || s == "is" || s == "where" || s == "matches" || s == "has") {
                    auto& x = add(s == "not" ? Simple::Not : s == "where" ? Simple::Where : s == "has" ? Simple::Has : Simple::Is); if (!parseSelectorList(a, b, x.subs, s == "has")) return false;
                    uint32_t mx = 0; for (auto& k : x.subs) mx = std::max(mx, k.spec); if (s != "where") sel.spec += mx;
                } else if ((s == "host" || s == "host-context") && !el) { auto& x = add(s == "host" ? Simple::Host : Simple::HostContext); if (!parseSelectorList(a, b, x.subs)) return false; uint32_t mx = 0; for (auto& k : x.subs) mx = std::max(mx, k.spec); sel.spec += (1 << 10) + mx; sel.special |= 1; }
                else if (s == "slotted" && el) { auto& x = add(Simple::Slotted); if (!parseSelectorList(a, b, x.subs)) return false; uint32_t mx = 0; for (auto& k : x.subs) mx = std::max(mx, k.spec); sel.spec += 1 + mx; sel.special |= 2; }
                else if (s == "part" && el) { auto& x = add(Simple::Part); for (const Token* p = a; p < b; p++) if (p->is(Tok::Ident)) x.name += (x.name.empty() ? "" : " ") + p->s; sel.spec += 1; sel.special |= 4; }
                else if (s == "lang" || s == "dir") { auto& x = add(s == "lang" ? Simple::Lang : Simple::Dir); for (const Token* p = a; p < b; p++) if (p->is(Tok::Ident) || p->is(Tok::String)) x.name = lower(p->s); sel.spec += 1 << 10; }
                else return false;
            } else return false;
        } else break;
    }
    return any;
}
static bool parseSelector(TS q, Selector& s, bool relative) {
    char comb = 0; q.ws();
    auto combOf = [](const Token& t) -> char { return t.delim('>') ? '>' : t.delim('+') ? '+' : t.delim('~') ? '~' : 0; };
    if (relative) { comb = combOf(q.cur()); if (comb) { q.p++; q.ws(); } else comb = ' '; }
    while (!q.end()) {
        Compound c; c.comb = comb; if (!parseCompound(q, c, s)) return false; s.chain.push_back(std::move(c));
        bool w = q.ws(); if (q.end()) break; char k = combOf(q.cur());
        if (k) { comb = k; q.p++; q.ws(); if (q.end()) return false; } else if (w) comb = ' '; else return false;
    }
    return !s.chain.empty();
}
bool parseSelectorList(const Token* b, const Token* e, std::vector<Selector>& out, bool relative) {
    const Token* a = b; int d = 0;
    for (const Token* p = b;; p++) {
        if (p == e || (d == 0 && p->is(Tok::Comma))) { Selector s; if (!parseSelector({a, p}, s, relative)) return false; out.push_back(std::move(s)); if (p == e) break; a = p + 1; continue; }
        if (p->is(Tok::Func) || p->is(Tok::LParen) || p->is(Tok::LBracket)) d++; else if (p->is(Tok::RParen) || p->is(Tok::RBracket)) d--;
    }
    return !out.empty();
}
bool parseSelectorList(std::string_view s, std::vector<Selector>& out) { Tokens t = tokenizeCss(s); return parseSelectorList(t.data(), t.data() + t.size(), out); }

static bool nthOk(const Simple& s, const Node* n, bool last, bool type) {
    if (!n->parent) return false; auto& c = n->parent->children; int i = 0;
    if (!last) { for (auto* k : c) { if (!k->isText && (!type || k->tag == n->tag)) i++; if (k == n) break; } }
    else for (size_t j = c.size(); j-- > 0;) { if (!c[j]->isText && (!type || c[j]->tag == n->tag)) i++; if (c[j] == n) break; }
    int d = i - s.b; return s.a == 0 ? d == 0 : d / s.a >= 0 && d % s.a == 0;
}
static bool isField(const Node* n) { return n->tag == "input" || n->tag == "textarea" || n->tag == "select" || n->tag == "button" || n->tag == "option" || n->tag == "fieldset"; }
static bool matchFrom(const Selector& s, int i, const Node* n, const Node* scope);
static bool hasMatch(const Selector& s, const Node* n) {
    char c = s.chain[0].comb; bool f = false;
    std::function<void(const Node*, bool)> go = [&](const Node* k, bool deep) { if (f || k->isText) return; if (matches(s, k, n)) { f = true; return; } if (deep) for (auto* x : k->children) go(x, true); };
    if (c == '+' || c == '~') { if (!n->parent) return false; bool after = false; for (auto* k : n->parent->children) { if (after && !k->isText) { go(k, s.chain.size() > 1); if (c == '+' || f) break; } if (k == n) after = true; } }
    else for (auto* k : n->children) go(k, c == ' ' || s.chain.size() > 1);
    return f;
}
static thread_local const Node* gHost = nullptr;  // anfitrión del árbol de la hoja que se está comparando
static bool simpleOk(const Simple& s, const Node* n, const Node* scope) {
    switch (s.k) {
        case Simple::Tag: return n->tag == s.name;
        case Simple::Class: return n->hasClass(s.name);
        case Simple::Id: { auto* a = n->attr("id"); return a && *a == s.name; }
        case Simple::Attr: {
            auto* a = n->attr(s.name); if (!a) return false; if (!s.op) return true; std::string v = s.ci ? lower(*a) : *a, w = s.ci ? lower(s.value) : s.value;
            switch (s.op) { case '=': return v == w; case '^': return !w.empty() && v.rfind(w, 0) == 0; case '$': return !w.empty() && v.size() >= w.size() && v.compare(v.size() - w.size(), w.size(), w) == 0;
                case '*': return !w.empty() && v.find(w) != std::string::npos; case '|': return v == w || v.rfind(w + "-", 0) == 0; case '~': { v = " " + v + " "; return !w.empty() && v.find(" " + w + " ") != std::string::npos; } } return false; }
        case Simple::Hover: return n->hover; case Simple::Active: return n->active; case Simple::Focus: return n->focus; case Simple::FocusVisible: return n->focus && n->focusVisible;
        case Simple::FocusWithin: { bool f = false; Document::each(const_cast<Node*>(n), [&](Node* k) { f |= k->focus; }); return f; }
        case Simple::Checked: return n->tag == "option" ? n->has("selected") : n->checked;
        case Simple::Disabled: return isField(n) && n->disabled(); case Simple::Enabled: return isField(n) && !n->disabled();
        case Simple::Root: return !n->parent && n->tag == "html"; case Simple::Empty: for (auto* c : n->children) if (!c->isText || !c->data.empty()) return false; return true;
        case Simple::Nth: return nthOk(s, n, false, false); case Simple::NthLast: return nthOk(s, n, true, false); case Simple::NthType: return nthOk(s, n, false, true); case Simple::NthLastType: return nthOk(s, n, true, true);
        case Simple::Not: for (auto& k : s.subs) if (matches(k, n, scope)) return false; return true;
        case Simple::Is: case Simple::Where: for (auto& k : s.subs) if (matches(k, n, scope)) return true; return false;
        case Simple::Has: for (auto& k : s.subs) if (hasMatch(k, n)) return true; return false;
        case Simple::Link: return (n->tag == "a" || n->tag == "area") && n->has("href");
        case Simple::PlaceholderShown: return n->has("placeholder") && n->value.empty(); case Simple::Required: return n->has("required"); case Simple::Optional: return isField(n) && !n->has("required");
        case Simple::ReadOnly: return !(n->tag == "input" || n->tag == "textarea") || n->has("readonly"); case Simple::Indeterminate: return n->tag == "progress" && !n->has("value"); case Simple::Never: return false;
        case Simple::Host: if (!gHost) return n == scope || (!scope && !n->parent); if (n != gHost) return false; if (s.subs.empty()) return true; { const Node* h = gHost; gHost = nullptr; bool ok = false; for (auto& k : s.subs) ok |= matches(k, n); gHost = h; return ok; }
        case Simple::HostContext: { if (n != gHost) return false; const Node* h = gHost; gHost = nullptr; bool ok = false; for (const Node* p = n; p && !ok; p = p->flat()) for (auto& k : s.subs) ok |= matches(k, p); gHost = h; return ok; }
        case Simple::Slotted: case Simple::Part: return true;  // los comprueba matchesIn
        case Simple::Defined: return !n->undefined; case Simple::PopoverOpen: return n->top == 1; case Simple::Modal: return n->top == 2; case Simple::Open: return n->has("open") || n->top;
        case Simple::Valid: case Simple::Invalid: { if (!isField(n) && n->tag != "form") return false; bool bad = n->tag != "form" && !n->disabled() && n->has("required") && (n->inputType() == "checkbox" ? !n->checked : n->value.empty()); return bad == (s.k == Simple::Invalid); }
        case Simple::Lang: for (const Node* p = n; p; p = p->up()) if (auto* a = p->attr("lang")) { std::string l = lower(*a); return l == s.name || l.rfind(s.name + "-", 0) == 0; } return false; case Simple::Dir: for (const Node* p = n; p; p = p->up()) if (auto* a = p->attr("dir")) return lower(*a) == s.name; return s.name == "ltr";
    }
    return false;
}
static const Node* prevEl(const Node* n) { if (!n->parent) return nullptr; const Node* p = nullptr; for (auto* k : n->parent->children) { if (k == n) return p; if (!k->isText) p = k; } return nullptr; }
static bool matchFrom(const Selector& s, int i, const Node* n, const Node* scope) {
    if (gHost && n == gHost && (s.special & 1) == 0) return false; if (gHost && n == gHost) { bool h = false; for (auto& p : s.chain[i].parts) h |= p.k == Simple::Host || p.k == Simple::HostContext; if (!h) return false; }
    for (auto& p : s.chain[i].parts) if (!simpleOk(p, n, scope)) return false;
    char c = s.chain[i].comb;
    if (i == 0) {  // selector relativo (:has): el ancla es scope
        if (!c || !scope) return true;
        if (c == '>') return n->parent == scope; if (c == '+') return prevEl(n) == scope; if (c == '~') { for (auto* k = prevEl(n); k; k = prevEl(k)) if (k == scope) return true; return false; }
        return n != scope && scope->contains(n);
    }
    auto upTo = [](const Node* k) -> const Node* { const Node* p = k == gHost ? nullptr : k->parent; return p && p->host ? p->host == gHost ? p->host : nullptr : p; }; if (c == '>') { auto* p = upTo(n); return p && matchFrom(s, i - 1, p, scope); }
    if (c == '+') { auto* k = prevEl(n); return k && matchFrom(s, i - 1, k, scope); }
    if (c == '~') { for (auto* k = prevEl(n); k; k = prevEl(k)) if (matchFrom(s, i - 1, k, scope)) return true; return false; }
    for (auto* k = upTo(n); k; k = upTo(k)) if (matchFrom(s, i - 1, k, scope)) return true;
    return false;
}
bool matches(const Selector& s, const Node* n, const Node* scope) { return !n->isText && matchFrom(s, (int)s.chain.size() - 1, n, scope); }

static bool matchHost(const Selector& s, const Node* n, const Node* h) { gHost = h; bool r = matches(s, n); gHost = nullptr; return r; }
bool matchesIn(const Selector& s, const Node* n, const Node* root, bool ua) {
    if (ua) return matches(s, n); const Node* t = n->tree(); const Node* mine = t->host ? t : nullptr; const Node* h = root ? root->host : nullptr;
    if (s.special & 2) { const Node* k = n->slot; if (!k || k->tree() != root) return false; bool ok = false; for (auto& p : s.chain.back().parts) if (p.k == Simple::Slotted) for (auto& x : p.subs) ok |= matches(x, n); return ok && matchHost(s, k, h); }
    if (s.special & 4) { if (!mine || !n->has("part")) return false; const Node* k = mine->host; if ((k->tree()->host ? k->tree() : nullptr) != root) return false; std::string v = " " + n->attrOr("part") + " "; for (auto& p : s.chain.back().parts) if (p.k == Simple::Part) for (size_t i = 0; i < p.name.size();) { size_t j = p.name.find(' ', i); if (j == std::string::npos) j = p.name.size(); if (v.find(" " + p.name.substr(i, j - i) + " ") == std::string::npos) return false; i = j + 1; } return matchHost(s, k, h); }
    if (root == mine) return n == h ? false : matchHost(s, n, h); return h && n == h && (s.special & 1) && matchHost(s, n, h);
}

// ================================================================ declaraciones y reglas
static bool hasVar(const Token* a, const Token* b) { for (; a < b; a++) if (a->func("var") || a->func("env")) return true; return false; }
static void warn(std::vector<std::string>* w, const std::string& s) { if (w && std::find(w->begin(), w->end(), s) == w->end()) w->push_back(s); }
// Comprueba en el análisis que el valor sea válido: así una declaración inválida se ignora, como pide CSS.
static bool validValue(int id, const Tokens& v) {
    if (v.size() == 1 && (v[0].ident("inherit") || v[0].ident("initial") || v[0].ident("unset") || v[0].ident("revert"))) return true;
    static const Env env; static const Style parent; Style tmp; ParseCtx c{&env, &parent}; return props()[id].parse(tmp, v, c);
}
static void parseDeclTokens(TS q, std::vector<Decl>& out, std::vector<std::string>* w) {
    while (!q.end()) {
        q.ws(); if (q.cur().is(Tok::Semi)) { q.p++; continue; } if (q.end()) break;
        const Token* start = q.p; int d = 0; const Token* f = q.p;
        if (!(q.cur().is(Tok::Ident) && q.cur().s.rfind("--", 0) == 0)) {  // regla dentro de un atributo style: se salta completa, sin perder lo que sigue
            const Token* g = q.p; int k = 0; for (; g < q.e; g++) { if (!k && (g->is(Tok::Semi) || g->is(Tok::LBrace))) break; if (g->is(Tok::Func) || g->is(Tok::LParen) || g->is(Tok::LBracket)) k++; else if (g->is(Tok::RParen) || g->is(Tok::RBracket)) k--; }
            if (g < q.e && g->is(Tok::LBrace)) { warn(w, "reglas anidadas no soportadas: " + tokensToString(Tokens(q.p, g))); int n = 0; for (; g < q.e; g++) { if (g->is(Tok::LBrace)) n++; else if (g->is(Tok::RBrace) && !--n) { g++; break; } } q.p = g; continue; }
        }
        for (; f < q.e; f++) { if (f->is(Tok::Func) || f->is(Tok::LParen) || f->is(Tok::LBracket) || f->is(Tok::LBrace)) d++; else if (f->is(Tok::RParen) || f->is(Tok::RBracket) || f->is(Tok::RBrace)) d--; else if (!d && f->is(Tok::Semi)) break; }
        TS k{start, f}; q.p = f < q.e ? f + 1 : f;
        if (!k.cur().is(Tok::Ident)) continue;
        std::string name = k.cur().s; bool cust = name.rfind("--", 0) == 0; if (!cust) name = lower(name); k.p++; k.ws(); if (!k.cur().is(Tok::Colon)) { warn(w, "declaración sin ':' cerca de \"" + name + "\""); continue; } k.p++; k.ws();
        const Token *a = k.p, *b = k.e; while (b > a && b[-1].is(Tok::WS)) b--;
        bool imp = false; if (b - a >= 2 && b[-1].ident("important")) { const Token* x = b - 2; while (x > a && x->is(Tok::WS)) x--; if (x->delim('!')) { imp = true; b = x; while (b > a && b[-1].is(Tok::WS)) b--; } }
        Decl dc; dc.important = imp; dc.hasVar = hasVar(a, b); dc.value.assign(a, b);
        if (cust) { dc.custom = name; out.push_back(std::move(dc)); continue; }
        if (dc.value.empty()) continue;
        int id = propId(name), sh = shorthandId(name);
        if (sh >= 0) {
            if (dc.hasVar) { dc.prop = sh; out.push_back(std::move(dc)); continue; }
            std::vector<std::pair<int, Tokens>> ex; bool ok = expandShorthand(name, dc.value, ex); if (ok) for (auto& e : ex) if (!validValue(e.first, e.second)) ok = false;
            if (!ok) { warn(w, "valor no soportado: " + name + ": " + tokensToString(dc.value)); continue; }
            for (auto& e : ex) { Decl x; x.prop = e.first; x.value = e.second; x.important = imp; out.push_back(std::move(x)); }
        } else if (id >= 0) {
            if (!dc.hasVar && !validValue(id, dc.value)) { warn(w, "valor no soportado: " + name + ": " + tokensToString(dc.value)); continue; }
            dc.prop = id; out.push_back(std::move(dc));
        } else if (name[0] != '-') { static const std::set<std::string> quiet{"will-change", "contain", "text-rendering", "scroll-behavior", "scrollbar-width", "scrollbar-color", "scrollbar-gutter", "overscroll-behavior", "overscroll-behavior-x", "overscroll-behavior-y", "tab-size", "font-smooth", "content-visibility", "color-scheme", "text-size-adjust", "caret-color", "resize", "font-variant-numeric", "font-feature-settings", "user-drag", "print-color-adjust"}; bool none = (name == "outline" || name == "clip-path" || name == "outline-style" || name == "outline-width") && !dc.value.empty() && (dc.value[0].ident("none") || (dc.value[0].is(Tok::Num) && dc.value[0].num == 0)); if (!quiet.count(name) && !none) warn(w, "propiedad no soportada: " + name); }  // las de quiet solo son ajustes finos: ignorarlas no cambia el contenido
    }
}
std::vector<Decl> parseDecls(std::string_view css, std::vector<std::string>* w) { Tokens t = tokenizeCss(css); std::vector<Decl> r; parseDeclTokens({t.data(), t.data() + t.size()}, r, w); return r; }

static int layerId(StyleSheet& s, const std::string& n) { static int anon = 0; std::string k = n.empty() ? "\x01" + std::to_string(++anon) : n; for (size_t i = 0; i < s.layers.size(); i++) if (s.layers[i] == k) return (int)i; s.layers.push_back(k); return (int)s.layers.size() - 1; }
static std::vector<std::string> layerNames(const Tokens& p, const std::string& parent) { std::vector<std::string> r(1); for (auto& t : p) { if (t.is(Tok::Comma)) r.emplace_back(); else if (t.is(Tok::Ident)) r.back() += t.s; else if (t.delim('.')) r.back() += '.'; } for (auto& x : r) if (!parent.empty()) x = parent + "." + x; return r; }
// nest: selector de la regla que contiene a esta (anidamiento de CSS). nullptr en el nivel superior.
static void parseRules(StyleSheet& s, TS q, bool ua, const StyleSheet::Import& imp, int media, int depth, int layer = -1, const Tokens* nest = nullptr);
static void styleBlock(StyleSheet& s, const Tokens& sel, TS body, bool ua, int media, int depth, int layer) {  // declaraciones y reglas anidadas
    Rule r; r.ua = ua; r.media = media; r.layer = layer; r.container = s.curContainer; if (!parseSelectorList(sel.data(), sel.data() + sel.size(), r.selectors)) { warn(&s.warnings, "selector no soportado: " + tokensToString(sel)); return; } for (auto& k : r.selectors) if (k.pseudo == PseudoEl::Unsupported) if (tokensToString(sel).find("::-webkit-scrollbar") == std::string::npos) warn(&s.warnings, "pseudoelemento no soportado: " + tokensToString(sel));
    Tokens flat, inner; bool any = false; while (!body.end()) { body.ws(); if (body.end()) break; const Token* a = body.p; if (body.cur().is(Tok::Semi)) { body.p++; continue; } bool cust = body.cur().is(Tok::Ident) && body.cur().s.rfind("--", 0) == 0; int d = 0; const Token* g = a; for (; g < body.e; g++) { if (!d && (g->is(Tok::Semi) || (!cust && g->is(Tok::LBrace)))) break; if (g->is(Tok::Func) || g->is(Tok::LParen) || g->is(Tok::LBracket) || g->is(Tok::LBrace)) d++; else if (g->is(Tok::RParen) || g->is(Tok::RBracket) || g->is(Tok::RBrace)) d--; } if (g < body.e && g->is(Tok::LBrace)) { body.p = g; body.block(); inner.insert(inner.end(), a, body.p); any = true; } else { flat.insert(flat.end(), a, g); flat.push_back({Tok::Semi}); body.p = g; } }
    parseDeclTokens({flat.data(), flat.data() + flat.size()}, r.decls, &s.warnings); if (!r.decls.empty() || !any) s.rules.push_back(std::move(r)); if (any && depth < 12) parseRules(s, {inner.data(), inner.data() + inner.size()}, ua, {}, media, depth + 1, layer, &sel);
}
static void parseRules(StyleSheet& s, TS q, bool ua, const StyleSheet::Import& imp, int media, int depth, int layer, const Tokens* nest) {
    while (true) {
        q.ws(); if (q.end()) return;
        const Token* a = q.p;
        if (q.cur().is(Tok::At)) {
            std::string n = lower(q.cur().s); q.p++; q.ws(); a = q.p;
            while (!q.end() && !q.cur().is(Tok::LBrace) && !q.cur().is(Tok::Semi)) { if (q.cur().is(Tok::Func) || q.cur().is(Tok::LParen)) q.block(); else q.p++; }
            const Token* b = q.p; Tokens prelude(a, b); while (!prelude.empty() && prelude.back().is(Tok::WS)) prelude.pop_back();
            if (q.cur().is(Tok::Semi) || q.end()) {
                if (!q.end()) q.p++;
                if (n == "import" && imp && depth < 8 && !prelude.empty()) {
                    std::string u; if (prelude[0].is(Tok::String) || prelude[0].is(Tok::Url)) u = prelude[0].s; else if (prelude[0].func("url") && prelude.size() > 1) u = prelude[1].s;
                    if (!u.empty()) s.parse(imp(u), ua, imp, media, depth + 1);
                } else if (n == "layer") { for (auto& k : layerNames(prelude, layer < 0 ? "" : s.layers[layer])) layerId(s, k); } else if (n != "charset") warn(&s.warnings, "regla no soportada: @" + n);
                continue;
            }
            auto [ba, bb] = q.block(); TS body{ba, bb}; auto sub = [&](TS b, int m, int l) { bool decl = false; if (nest) { TS k = b; k.ws(); decl = true; styleBlock(s, *nest, b, ua, m, depth, l); } if (!decl) parseRules(s, b, ua, imp, m, depth, l); };
            if (n == "media") {
                Tokens m = prelude; if (media >= 0) { m = s.media[media]; m.push_back({Tok::Ident, 0, 0, "and"}); m.push_back({Tok::LParen}); m.insert(m.end(), prelude.begin(), prelude.end()); m.push_back({Tok::RParen}); }
                s.media.push_back(m); sub(body, (int)s.media.size() - 1, layer);
            } else if (n == "container") { StyleSheet::Container c; c.up = s.curContainer; size_t i = 0; if (!prelude.empty() && prelude[0].is(Tok::Ident) && !prelude[0].ident("not")) { c.name = prelude[0].s; i = 1; } c.cond.assign(prelude.begin() + i, prelude.end()); s.containers.push_back(c); int was = s.curContainer; s.curContainer = (int)s.containers.size() - 1; sub(body, media, layer); s.curContainer = was;
            } else if (n == "layer") { std::string base = layer < 0 ? "" : s.layers[layer]; sub(body, media, layerId(s, prelude.empty() ? "" : layerNames(prelude, base)[0])); } else if (n == "property") continue;
            else if (n == "supports") {
                bool neg = !prelude.empty() && prelude[0].ident("not"), ok = false; TS k{prelude.data(), prelude.data() + prelude.size()};
                while (!k.end() && !k.cur().is(Tok::LParen)) k.p++; if (!k.end()) { auto [x, y] = k.block(); std::vector<Decl> d; parseDeclTokens({x, y}, d, nullptr); ok = !d.empty(); }
                if (ok != neg) sub(body, media, layer);
            } else if (n == "keyframes" || n == "-webkit-keyframes") {
                if (prelude.empty()) continue; auto& kf = s.keyframes[prelude[0].s]; kf.clear();
                while (true) {
                    body.ws(); if (body.end()) break; std::vector<float> at;
                    while (!body.end() && !body.cur().is(Tok::LBrace)) { if (body.cur().is(Tok::Pct)) at.push_back(body.cur().num / 100); else if (body.cur().ident("from")) at.push_back(0); else if (body.cur().ident("to")) at.push_back(1); body.p++; }
                    if (body.end()) break; auto [x, y] = body.block(); std::vector<Decl> d; parseDeclTokens({x, y}, d, &s.warnings); for (float f : at) kf.push_back({f, d});
                }
                std::stable_sort(kf.begin(), kf.end(), [](auto& a, auto& b) { return a.at < b.at; });
            } else if (n == "font-face") {
                FontFace f; Tokens cur; std::string name; auto flush = [&] { if (name == "font-family") for (auto& t : cur) { if (!t.is(Tok::WS)) { f.family = t.s; break; } } else if (name == "src") { for (size_t i = 0; i < cur.size(); i++) { if (cur[i].is(Tok::Url)) f.src = cur[i].s; else if (cur[i].func("url") && i + 1 < cur.size()) f.src = cur[i + 1].s; else continue; break; } }
                    else if (name == "font-weight") for (auto& t : cur) { if (t.is(Tok::Num)) { f.weight = (int)t.num; break; } if (t.ident("bold")) f.weight = 700; } else if (name == "font-style") for (auto& t : cur) if (t.ident("italic")) f.italic = true; name.clear(); cur.clear(); };
                bool val = false; for (; !body.end(); body.p++) { if (body.cur().is(Tok::Semi)) { flush(); val = false; } else if (!val && body.cur().is(Tok::Ident)) name = lower(body.cur().s); else if (!val && body.cur().is(Tok::Colon)) val = true; else if (val) cur.push_back(body.cur()); } flush();
                if (!f.family.empty() && !f.src.empty()) s.fonts.push_back(f);
            } else warn(&s.warnings, "regla no soportada: @" + n);
            continue;
        }
        while (!q.end() && !q.cur().is(Tok::LBrace)) { if (q.cur().is(Tok::Func) || q.cur().is(Tok::LParen) || q.cur().is(Tok::LBracket)) q.block(); else q.p++; }
        const Token* b = q.p; if (q.end()) return; auto [x, y] = q.block();
        while (b > a && b[-1].is(Tok::WS)) b--; Tokens sel; if (!nest) sel.assign(a, b);
        else { auto par = [&] { sel.push_back({Tok::Colon}); sel.push_back({Tok::Func, 0, 0, "is"}); sel.insert(sel.end(), nest->begin(), nest->end()); sel.push_back({Tok::RParen}); }; const Token* i = a; while (i < b) { const Token* j = i; int d = 0; bool amp = false; for (; j < b; j++) { if (j->is(Tok::Func) || j->is(Tok::LParen) || j->is(Tok::LBracket)) d++; else if (j->is(Tok::RParen) || j->is(Tok::RBracket)) d--; else if (!d && j->is(Tok::Comma)) break; amp |= j->delim('&'); } while (i < j && i->is(Tok::WS)) i++; if (!amp) { par(); sel.push_back({Tok::WS}); } for (; i < j; i++) if (i->delim('&')) par(); else sel.push_back(*i); if (j < b) { sel.push_back(*j); j++; } i = j; } }
        styleBlock(s, sel, {x, y}, ua, media, depth, layer);
    }
}
void StyleSheet::parse(std::string_view css, bool ua, const Import& imp, int m, int depth) { Tokens t = tokenizeCss(css); parseRules(*this, {t.data(), t.data() + t.size()}, ua, imp, m, depth); }
bool StyleSheet::mediaMatches(int i, const Env& env) const { return i < 0 || evalMedia(media[i], env); }

// ================================================================ media queries
static thread_local const Style* gCont = nullptr; static thread_local bool gContH = false;  // evaluando @container
static bool mediaExpr(TS& q, const Env& env);
static bool lenPx(const Token& t, float& v) { if (t.is(Tok::Num)) { v = t.num; return true; } if (!t.is(Tok::Dim)) return false; std::string u = lower(t.s); if (u == "px") v = t.num; else if (u == "em" || u == "rem") v = t.num * 16; else if (u == "dppx" || u == "x") v = t.num; else if (u == "dpi") v = t.num / 96; else return false; return true; }
static bool feature(TS q, const Env& env) {
    q.ws(); if (q.cur().is(Tok::LParen) || q.cur().ident("not")) return mediaExpr(q, env);
    auto val = [&](const std::string& n, float& v) { if (n == "width" || (gCont && n == "inline-size")) v = env.width; else if (n == "height" || (gCont && n == "block-size")) v = env.height; else if (n == "aspect-ratio") v = env.width / env.height; else if (n == "resolution") v = env.scale; else return false; return true; };
    auto numAt = [&](TS& k, float& v) { if (!lenPx(k.cur(), v)) return false; k.p++; k.ws(); if (k.cur().delim('/')) { k.p++; k.ws(); float d; if (!lenPx(k.cur(), d)) return false; v /= d; k.p++; k.ws(); } return true; };
    auto cmp = [&](TS& k, int& op) { bool lt = k.cur().delim('<'), gt = k.cur().delim('>'), eq = k.cur().delim('='); if (!lt && !gt && !eq) return false; k.p++; bool e2 = eq; if (!eq && k.cur().delim('=')) { e2 = true; k.p++; } k.ws(); op = lt ? (e2 ? -2 : -1) : gt ? (e2 ? 2 : 1) : 0; return true; };
    auto test = [](float a, int op, float b) { return op == 0 ? std::fabs(a - b) < .01f : op == -1 ? a < b : op == -2 ? a <= b : op == 1 ? a > b : a >= b; };
    float x, v, y; int op;
    if (!q.cur().is(Tok::Ident)) {  // 400px <= width < 800px
        if (!numAt(q, x) || !cmp(q, op) || !val(lower(q.cur().s), v)) return false; if (!test(x, op, v)) return false; q.p++; q.ws(); if (q.end()) return true; if (!cmp(q, op) || !numAt(q, y)) return false; return test(v, op, y);
    }
    std::string n = lower(q.cur().s); q.p++; q.ws();
    if (cmp(q, op)) return val(n, v) && numAt(q, y) && test(v, op, y);
    bool hasVal = q.cur().is(Tok::Colon); if (hasVal) { q.p++; q.ws(); }
    std::string id = q.cur().is(Tok::Ident) ? lower(q.cur().s) : "";
    if (n == "prefers-color-scheme") return id == (env.dark ? "dark" : "light");
    if (n == "prefers-reduced-motion") return !hasVal ? env.reducedMotion : id == (env.reducedMotion ? "reduce" : "no-preference");
    if (n == "orientation") return id == (env.height >= env.width ? "portrait" : "landscape");
    if (n == "hover" || n == "any-hover") return !hasVal ? !env.touch : id == (env.touch ? "none" : "hover");
    if (n == "pointer" || n == "any-pointer") return !hasVal ? true : id == (env.touch ? "coarse" : "fine");
    if (n == "-w2n-platform") return id == platformName(env.platform);
    if (n == "color") return true;
    bool mn = n.rfind("min-", 0) == 0, mx = n.rfind("max-", 0) == 0; if (mn || mx) n = n.substr(4);
    if (!val(n, v)) return false; if (!hasVal) return v != 0; if (!numAt(q, y)) return false;
    return mn ? v >= y : mx ? v <= y : std::fabs(v - y) < .01f;
}
static bool mediaExpr(TS& q, const Env& env) {
    bool res = true, first = true, orMode = false;
    while (true) {
        q.ws(); if (q.end()) break; bool neg = false, r = false;
        if (q.cur().ident("not")) { neg = true; q.p++; q.ws(); } if (q.cur().ident("only")) { q.p++; q.ws(); }
        if (q.cur().is(Tok::LParen)) { auto [a, b] = q.block(); r = feature({a, b}, env); } else if (gCont && q.cur().func("style")) { auto [a, b] = q.block(); const Token* k = a; while (k < b && k->is(Tok::WS)) k++; if (k < b) { std::string n = k->s; while (k < b && !k->is(Tok::Colon)) k++; auto trim = [](std::string x) { size_t i = x.find_first_not_of(' '), j = x.find_last_not_of(' '); return i == std::string::npos ? std::string() : x.substr(i, j - i + 1); }; std::string want = k < b ? trim(tokensToString(Tokens(k + 1, b))) : ""; if (gCont->custom) if (auto it = gCont->custom->find(n); it != gCont->custom->end()) r = want.empty() || trim(tokensToString(it->second)) == want; } } else if (q.cur().is(Tok::Ident)) { r = q.cur().ident("all") || q.cur().ident("screen"); q.p++; } else return false;
        if (neg) r = !r; res = first ? r : orMode ? (res || r) : (res && r); first = false; q.ws();
        if (q.cur().ident("and")) { orMode = false; q.p++; } else if (q.cur().ident("or")) { orMode = true; q.p++; } else break;
    }
    return res && q.end();
}
bool evalContainer(const Tokens& t, float w, float h, bool sizeH, const Style& s) { Env e; e.width = w; e.height = sizeH ? h : NAN; gCont = &s; gContH = sizeH; TS q{t.data(), t.data() + t.size()}; bool r = mediaExpr(q, e); gCont = nullptr; return r; }
bool evalMedia(const Tokens& t, const Env& env) {
    if (t.empty()) return true; const Token *a = t.data(), *e = a + t.size(); int d = 0;
    for (const Token* p = a;; p++) {
        if (p == e || (!d && p->is(Tok::Comma))) { TS q{a, p}; if (mediaExpr(q, env)) return true; if (p == e) return false; a = p + 1; continue; }
        if (p->is(Tok::LParen) || p->is(Tok::Func)) d++; else if (p->is(Tok::RParen)) d--;
    }
}

// ================================================================ índice
void RuleIndex::build(const std::vector<const StyleSheet*>& sheets, const Env& env) {
    id.clear(); ids.clear(); cls.clear(); tag.clear(); any.clear(); usesHover = usesActive = usesFocus = usesContainer = usesSelection = wide = usesSibling = usesNth = usesEdge = usesEmpty = usesWithin = usesIdAttr = false; styleAttr = 0; uint32_t order = 0;
    // Prioridad de @layer: por orden de aparición. Lo que está directamente en una capa gana a sus subcapas.
    std::map<std::string, int> seen; std::map<std::vector<int>, int> rank; auto key = [&](const std::string& n) { std::vector<int> k; for (size_t i = 0;;) { size_t j = n.find('.', i); std::string p = n.substr(0, j); k.push_back(seen.emplace(p, (int)seen.size()).first->second); if (j == std::string::npos) break; i = j + 1; } k.push_back(1 << 30); return k; }; for (auto* sh : sheets) for (auto& l : sh->layers) rank[key(l)] = 0; int rk = 0; for (auto& r : rank) r.second = ++rk;
    std::function<void(const Selector&)> scan = [&](const Selector& s) { for (auto& c : s.chain) { usesSibling |= c.comb == '+' || c.comb == '~'; for (auto& p : c.parts) { wide |= p.k == Simple::Has || p.k == Simple::Valid || p.k == Simple::Invalid || p.k == Simple::Indeterminate || p.k == Simple::HostContext; if (p.k == Simple::Nth || p.k == Simple::NthLast) (p.a == 0 && p.b == 1 && p.subs.empty() ? usesEdge : usesNth) = true; usesNth |= p.k == Simple::NthType || p.k == Simple::NthLastType; usesEmpty |= p.k == Simple::Empty; usesWithin |= p.k == Simple::FocusWithin; if (p.k == Simple::Id) ids.insert(p.name); usesIdAttr |= p.k == Simple::Attr && p.name == "id"; usesHover |= p.k == Simple::Hover; usesActive |= p.k == Simple::Active; usesFocus |= p.k == Simple::Focus || p.k == Simple::FocusVisible || p.k == Simple::FocusWithin; for (auto& x : p.subs) scan(x); } } };
    std::function<void(const Selector&, int)> own = [&](const Selector& s, int level) { bool down = true; for (size_t i = s.chain.size(); i-- > 0;) { int l = i + 1 == s.chain.size() ? level : down ? std::max(level, 2) : 3; for (auto& p : s.chain[i].parts) { if (p.k == Simple::Attr && p.name == "style") styleAttr = std::max(styleAttr, l); for (auto& x : p.subs) own(x, p.k == Simple::Is || p.k == Simple::Where || p.k == Simple::Not ? l : 3); } down &= s.chain[i].comb != '+' && s.chain[i].comb != '~'; } };
    for (auto* sh : sheets) {
        std::vector<char> ok(sh->media.size()); for (size_t i = 0; i < ok.size(); i++) ok[i] = evalMedia(sh->media[i], env);
        for (auto& r : sh->rules) {
            order++; if (r.media >= 0 && !ok[r.media]) continue;
            for (auto& s : r.selectors) {
                if (s.pseudo == PseudoEl::Unsupported) continue; scan(s); own(s, 1); Ref ref{&r, &s, order, r.ua ? 0 : r.layer >= 0 ? rank[key(sh->layers[r.layer])] : 1 << 20, sh}; usesContainer |= r.container >= 0; usesSelection |= s.pseudo == PseudoEl::Selection; const Simple *bi = nullptr, *bc = nullptr, *bt = nullptr;
                if (!(s.special & 6)) for (auto& p : s.chain.back().parts) { if (p.k == Simple::Id) bi = &p; else if (p.k == Simple::Class) bc = &p; else if (p.k == Simple::Tag) bt = &p; }
                (bi ? id[bi->name] : bc ? cls[bc->name] : bt ? tag[bt->name] : any).push_back(ref);
            }
        }
    }
}

// ================================================================ hoja del sistema
// Sin CSS del autor, la página usa la fuente, los colores y los espacios de la plataforma.
bool isSvgTag(const std::string& t) { static const std::set<std::string> k{"svg", "g", "path", "rect", "circle", "ellipse", "line", "polyline", "polygon", "text", "tspan", "defs", "use", "symbol", "clippath", "mask", "lineargradient", "radialgradient", "stop", "pattern", "marker", "image"}; return k.count(t) > 0; }
std::string uaStylesheet(const Env& e) {
    char pm[16], ps[16]; snprintf(pm, sizeof pm, "%g", e.pageMargin); snprintf(ps, sizeof ps, "%g", e.paragraphSpacing);
    // Escala tipográfica nativa: Apple HIG (macOS / iOS), Material 3 y Fluent 2.
    struct H { float s[6]; int w[6]; };
    static const H hs[] = {{{2, 1.5f, 1.17f, 1, .83f, .67f}, {700, 700, 700, 700, 700, 700}}, {{26 / 13.f, 22 / 13.f, 17 / 13.f, 15 / 13.f, 1, 11 / 13.f}, {700, 700, 600, 600, 600, 600}},
        {{2, 28 / 17.f, 22 / 17.f, 20 / 17.f, 1, 15 / 17.f}, {700, 700, 700, 600, 600, 600}}, {{2, 1.75f, 1.5f, 1.375f, 1, .875f}, {400, 400, 400, 400, 500, 500}}, {{28 / 14.f, 20 / 14.f, 18 / 14.f, 1, 1, 12 / 14.f}, {600, 600, 600, 600, 600, 400}}};
    const H& h = hs[(int)e.platform]; std::string r = R"(
html,body,div,section,article,aside,header,footer,main,nav,p,h1,h2,h3,h4,h5,h6,ul,ol,dl,dt,dd,figure,figcaption,blockquote,pre,form,fieldset,legend,address,details,summary,hr,search,hgroup{display:block}
head,script,style,title,meta,link,template,noscript,base,datalist,area,param,source,track,dialog:not([open]),[hidden]{display:none}
slot{display:contents} [popover]:not(:popover-open){display:none} [popover]{position:fixed;top:0;right:0;bottom:0;left:0;width:fit-content;height:fit-content;margin:auto;border:1px solid -w2n-separator;padding:.25em;overflow:auto;color:CanvasText;background:Canvas} :popover-open:not(dialog[open]){display:block} dialog:modal{position:fixed;overflow:auto;max-height:90%} dialog::backdrop{background:rgba(0,0,0,.1)}
li{display:list-item} img,video,audio,canvas,svg,iframe{display:inline-block} iframe{border:2px inset;overflow:hidden} video{object-fit:contain} audio{width:300px;height:54px} audio:not([controls]){display:none}
a:any-link{color:LinkText;cursor:pointer;text-decoration:underline}
b,strong{font-weight:bolder} i,em,cite,var,dfn{font-style:italic} u,ins{text-decoration:underline} s,del,strike{text-decoration:line-through}
small{font-size:.85em} big{font-size:1.2em} mark{background:Highlight} sub{vertical-align:sub;font-size:.75em} sup{vertical-align:super;font-size:.75em}
code,kbd,samp,pre,tt{font-family:ui-monospace,monospace} pre{white-space:pre}
button,input,select,textarea,progress,meter{display:inline-block;box-sizing:border-box;font-size:inherit;margin:0;text-align:start;letter-spacing:normal;text-transform:none;line-height:normal;color:FieldText;cursor:default}
input,select{white-space:nowrap} button{text-align:center;color:ButtonText;user-select:none} textarea{white-space:pre-wrap;cursor:text} [contenteditable]:not([contenteditable=false]){cursor:text;overflow-wrap:break-word} label{cursor:default} input[type=hidden]{display:none} input[type=color]{display:inline-block;width:44px;height:26px;border:1px solid -w2n-separator;border-radius:6px;cursor:pointer;box-sizing:border-box}
button:disabled,input:disabled,select:disabled,textarea:disabled{color:GrayText}
table{display:table;box-sizing:border-box;border-spacing:0} tr{display:table-row} td,th{display:table-cell;vertical-align:middle;padding:4px 8px} th{font-weight:600;text-align:start} thead{display:table-header-group} tbody{display:table-row-group} tfoot{display:table-footer-group} caption{display:table-caption;text-align:center} col,colgroup{display:table-column}
hr{border:0;border-top:1px solid -w2n-separator;margin:.75em 0} blockquote{margin:0 0 1em;padding-left:1em;border-left:3px solid -w2n-separator} fieldset{border:1px solid -w2n-separator;border-radius:8px;padding:.6em .9em;margin:0} legend{font-weight:600}
dd{margin-left:2em} figure{margin:0} ol{list-style-type:decimal} ul ul{list-style-type:circle} ul ul ul{list-style-type:square}
dialog{display:block;position:fixed;top:0;right:0;bottom:0;left:0;margin:auto;width:fit-content;height:fit-content;max-width:90%;padding:20px;border:1px solid -w2n-separator;border-radius:12px;background:Canvas;box-shadow:0 12px 40px rgba(0,0,0,.35)}
summary{cursor:pointer} details:not([open])>:not(summary){display:none}
html{font-family:system-ui;color:CanvasText;cursor:default}
)";
    r += std::string("body{margin:") + pm + "px} p,ul,ol,dl,pre,table{margin:0 0 " + ps + "em} ul,ol{padding-left:1.8em} ul ul,ul ol,ol ul,ol ol{margin-bottom:0} li>p:last-child,blockquote>:last-child,td>:last-child{margin-bottom:0}\n";
    for (int i = 0; i < 6; i++) { char b[160]; snprintf(b, sizeof b, "h%d{font-size:%gem;font-weight:%d;margin:%s 0 .4em}\n", i + 1, h.s[i], h.w[i], i ? "1em" : "0"); r += b; }
    r += "body>:first-child{margin-top:0}\n";
    return r;
}
}  // namespace w2n
