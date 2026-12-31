// Web2Native — tabla de propiedades CSS, parser de valores e interpolación.
#include "style.h"
#include <algorithm>
#include <cstring>
#include <functional>
#include "../third_party/lexbor/lexbor_bridge.h"

namespace w2n {

const char* platformName(Platform p) { static const char* n[] = {"headless", "macos", "ios", "android", "windows"}; return n[(int)p]; }

std::string lower(std::string_view s) { std::string r(s); for (auto& c : r) if (c >= 'A' && c <= 'Z') c += 32; return r; }
static bool ieq(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) { char x = a[i], y = b[i]; if (x >= 'A' && x <= 'Z') x += 32; if (x != y) return false; }
    return true;
}
bool Token::ident(std::string_view v) const { return type == Tok::Ident && ieq(s, v); }
bool Token::func(std::string_view v) const { return type == Tok::Func && ieq(s, v); }

Tokens tokenizeCss(std::string_view css) {
    Tokens out;
    w2n_css_tokenize(css.data(), css.size(), [](void* c, int type, double num, int flags, const char* s, size_t n) {
        Token t; t.type = (Tok)type; t.num = (float)num; t.flags = flags; t.s.assign(s, n);
        ((Tokens*)c)->push_back(std::move(t));
    }, &out);
    return out;
}

static std::string num2s(float v) { char b[32]; snprintf(b, sizeof b, "%g", v); return b; }
std::string tokensToString(const Tokens& ts) {
    std::string r;
    for (auto& t : ts) switch (t.type) {
        case Tok::Ident: r += t.s; break;
        case Tok::Func: r += t.s + "("; break;
        case Tok::At: r += "@" + t.s; break;
        case Tok::Hash: r += "#" + t.s; break;
        case Tok::String: { r += '"'; for (char c : t.s) { if (c == '"' || c == '\\') r += '\\'; r += c; } r += '"'; break; }
        case Tok::Url: r += "url(" + t.s + ")"; break;
        case Tok::WS: r += " "; break;
        case Tok::Dim: r += num2s(t.num) + t.s; break;
        case Tok::Delim: r += t.s; break;
        case Tok::Num: r += num2s(t.num); break;
        case Tok::Pct: r += num2s(t.num) + "%"; break;
        case Tok::Colon: r += ":"; break;
        case Tok::Semi: r += ";"; break;
        case Tok::Comma: r += ","; break;
        case Tok::LBracket: r += "["; break;
        case Tok::RBracket: r += "]"; break;
        case Tok::LParen: r += "("; break;
        case Tok::RParen: r += ")"; break;
        case Tok::LBrace: r += "{"; break;
        case Tok::RBrace: r += "}"; break;
        default: break;
    }
    return r;
}

// ================================================================ longitudes
float CalcExpr::eval(float base) const {
    if (op == Leaf) return pct == 0 ? px : px + pct * base;  // base NaN -> NaN
    if (op == Mul) return k * args[0].eval(base);
    float r = args[0].eval(base);
    for (size_t i = 1; i < args.size(); i++) {
        float v = args[i].eval(base);
        if (!def(v) || !def(r)) return NaN;
        r = op == Min ? std::min(r, v) : op == Max ? std::max(r, v) : r + v;
    }
    return r;
}
bool CalcExpr::hasPct() const { if (op == Leaf) return pct != 0; for (auto& a : args) if (a.hasPct()) return true; return false; }
bool Length::hasPct() const { return kind == Fixed ? pct != 0 : kind == Expr && expr->hasPct(); }
float Length::resolve(float base) const {
    if (kind == Fixed) return pct == 0 ? px : px + pct * base;
    if (kind == Expr) return expr->eval(base);
    return NaN;
}
bool Length::operator==(const Length& o) const {
    if (kind != o.kind || px != o.px || pct != o.pct) return false;
    return kind != Expr || expr == o.expr || *expr == *o.expr;
}

// ================================================================ cursor de tokens
struct Cur {
    const Token* p; const Token* e;
    explicit Cur(const Tokens& t) : p(t.data()), e(t.data() + t.size()) { ws(); }
    Cur(const Token* a, const Token* b) : p(a), e(b) { ws(); }
    void ws() { while (p < e && p->type == Tok::WS) p++; }
    bool end() const { return p >= e; }
    const Token& cur() const { static Token none; return p < e ? *p : none; }
    void next() { if (p < e) p++; ws(); }
    bool ident(std::string_view v) { if (cur().ident(v)) { next(); return true; } return false; }
    bool comma() { if (cur().is(Tok::Comma)) { next(); return true; } return false; }
    bool slash() { if (cur().delim('/')) { next(); return true; } return false; }
    // Consume el contenido de una función; p queda después de ')'.
    Cur args() {
        const Token* a = ++p; int d = 1;
        while (p < e) { if (p->type == Tok::Func || p->type == Tok::LParen) d++; else if (p->type == Tok::RParen && --d == 0) break; p++; }
        Cur c(a, p); if (p < e) p++; ws(); return c;
    }
};
static std::vector<Tokens> splitTop(const Tokens& t, Tok sep) {
    std::vector<Tokens> r(1); int d = 0;
    for (auto& k : t) {
        if (k.type == Tok::Func || k.type == Tok::LParen || k.type == Tok::LBracket) d++;
        if (k.type == Tok::RParen || k.type == Tok::RBracket) d--;
        if (d == 0 && k.type == sep) { r.emplace_back(); continue; }
        if (k.type == Tok::WS && r.back().empty()) continue;
        r.back().push_back(k);
    }
    for (auto& x : r) while (!x.empty() && x.back().type == Tok::WS) x.pop_back();
    if (sep == Tok::WS) r.erase(std::remove_if(r.begin(), r.end(), [](auto& x) { return x.empty(); }), r.end());
    return r;
}

// ================================================================ calc()
static bool unitToPx(const Token& t, const Style& s, ParseCtx& c, bool forFontSize, float& out) {
    float em = forFontSize ? (c.parent ? c.parent->fontSize : 16) : s.fontSize;
    std::string u = lower(t.s);
    if (u == "px") out = t.num;
    else if (u == "em") out = t.num * em;
    else if (u == "rem") out = t.num * c.rootFontSize;
    else if (u == "ch" || u == "ex") out = t.num * em * .5f;
    else if (u == "pt") out = t.num * 96 / 72;
    else if (u == "pc") out = t.num * 16;
    else if (u == "in") out = t.num * 96;
    else if (u == "cm") out = t.num * 96 / 2.54f;
    else if (u == "mm") out = t.num * 96 / 25.4f;
    else {
        float w = c.env->width, h = c.env->height;
        if (u.size() == 3 && (u[0] == 's' || u[0] == 'l' || u[0] == 'd') && u[1] == 'v') u = u.substr(1);  // svh, lvh, dvh
        if (u == "vw") out = t.num * w / 100; else if (u == "vh") out = t.num * h / 100;
        else if (u == "vmin") out = t.num * std::min(w, h) / 100; else if (u == "vmax") out = t.num * std::max(w, h) / 100;
        else if (u.size() > 3 - (u.size() == 3) && u[0] == 'c' && u[1] == 'q') { float cw = c.cw >= 0 ? c.cw : w, ch = c.ch >= 0 ? c.ch : h; std::string k = u.substr(2); if (k == "w" || k == "i") out = t.num * cw / 100; else if (k == "h" || k == "b") out = t.num * ch / 100; else if (k == "min") out = t.num * std::min(cw, ch) / 100; else if (k == "max") out = t.num * std::max(cw, ch) / 100; else return false; }
        else return false;
        c.viewport = true;
    }
    return true;
}
struct CalcVal { CalcExpr e; bool number = false; };
struct CalcParser {
    const Style& s; ParseCtx& c; bool fs; bool ok = true;
    static CalcExpr leaf(float px, float pct = 0) { CalcExpr e; e.px = px; e.pct = pct; return e; }
    CalcVal prim(Cur& q) {
        CalcVal v; const Token& t = q.cur();
        if (t.is(Tok::Num)) { v.e = leaf(t.num); v.number = true; q.next(); }
        else if (t.is(Tok::Pct)) { v.e = leaf(0, t.num / 100); q.next(); }
        else if (t.is(Tok::Dim)) { float px; if (!unitToPx(t, s, c, fs, px)) ok = false; else v.e = leaf(px); q.next(); }
        else if (t.is(Tok::LParen) || t.func("calc")) { Cur a = q.args(); v = sum(a); if (!a.end()) ok = false; }
        else if (t.func("min") || t.func("max") || t.func("clamp")) {
            bool isMin = t.func("min"), clamp = t.func("clamp"); Cur a = q.args(); std::vector<CalcVal> l;
            do l.push_back(sum(a)); while (ok && a.comma());
            if (!a.end() || l.empty() || (clamp && l.size() != 3)) { ok = false; return v; }
            v.number = l[0].number;
            for (auto& x : l) if (x.number != v.number) ok = false;
            auto mk = [&](CalcExpr::Op op, std::vector<CalcExpr> as) { CalcExpr e; e.op = op; e.args = std::move(as); if (!e.hasPct()) e = leaf(e.eval(0)); return e; };
            if (clamp) v.e = mk(CalcExpr::Max, {l[0].e, mk(CalcExpr::Min, {l[1].e, l[2].e})});
            else { std::vector<CalcExpr> as; for (auto& x : l) as.push_back(x.e); v.e = mk(isMin ? CalcExpr::Min : CalcExpr::Max, as); }
        } else ok = false;
        return v;
    }
    static CalcExpr scale(const CalcExpr& e, float k) { if (e.op == CalcExpr::Leaf) return leaf(e.px * k, e.pct * k); CalcExpr r; r.op = CalcExpr::Mul; r.k = k; r.args = {e}; return r; }
    CalcVal prod(Cur& q) {
        CalcVal a = prim(q);
        while (ok && (q.cur().delim('*') || q.cur().delim('/'))) {
            bool mul = q.cur().delim('*'); q.next(); CalcVal b = prim(q); if (!ok) break;
            if (mul) { if (b.number) a.e = scale(a.e, b.e.px); else if (a.number) { a.e = scale(b.e, a.e.px); a.number = false; } else ok = false; }
            else { if (!b.number || b.e.px == 0) ok = false; else a.e = scale(a.e, 1 / b.e.px); }
        }
        return a;
    }
    CalcVal sum(Cur& q) {
        CalcVal a = prod(q);
        while (ok && (q.cur().delim('+') || q.cur().delim('-'))) {
            float k = q.cur().delim('+') ? 1 : -1; q.next(); CalcVal b = prod(q); if (!ok) break;
            if (a.number != b.number) { ok = false; break; }
            CalcExpr bb = scale(b.e, k);
            if (a.e.op == CalcExpr::Leaf && bb.op == CalcExpr::Leaf) a.e = leaf(a.e.px + bb.px, a.e.pct + bb.pct);
            else { CalcExpr r; r.op = CalcExpr::Add; r.args = {a.e, bb}; a.e = r; }
        }
        return a;
    }
};
static bool isMath(const Token& t) { return t.func("calc") || t.func("min") || t.func("max") || t.func("clamp"); }

static bool parseLen(Cur& q, Style& s, ParseCtx& c, Length& out, bool forFont = false) {
    const Token& t = q.cur();
    if (t.is(Tok::Num)) { if (t.num != 0) return false; out = Length::fixed(0); q.next(); return true; }
    if (t.is(Tok::Pct)) { out = Length::percent(t.num == 0 ? 1e-30f : t.num / 100); q.next(); return true; }  // 0% conserva que es porcentaje: contra una base indefinida vale auto
    if (t.is(Tok::Dim)) { float px; if (!unitToPx(t, s, c, forFont, px)) return false; out = Length::fixed(px); q.next(); return true; }
    if (isMath(t)) {
        CalcParser p{s, c, forFont}; CalcVal v = p.prim(q); if (!p.ok || (v.number && v.e.px != 0)) return false;
        if (v.e.op == CalcExpr::Leaf) { out = Length::fixed(v.e.px); out.pct = v.e.pct; }
        else { out = Length::of(Length::Expr); out.expr = std::make_shared<CalcExpr>(v.e); }
        return true;
    }
    return false;
}
static bool parseNum(Cur& q, Style& s, ParseCtx& c, float& out) {
    if (q.cur().is(Tok::Num)) { out = q.cur().num; q.next(); return true; }
    if (isMath(q.cur())) { CalcParser p{s, c, false}; CalcVal v = p.prim(q); if (!p.ok || !v.number) return false; out = v.e.px; return true; }
    return false;
}

// ================================================================ color
static const struct { const char* n; uint32_t v; } kNamed[] = {
#include "named_colors.inc"
};
static uint8_t u8(float v) { return (uint8_t)std::lround(std::clamp(v, 0.f, 255.f)); }
static float hue2(float p, float q, float t) { if (t < 0) t += 1; if (t > 1) t -= 1; if (t < 1 / 6.f) return p + (q - p) * 6 * t; if (t < .5f) return q; if (t < 2 / 3.f) return p + (q - p) * (2 / 3.f - t) * 6; return p; }
static float gam(float x) { x = std::clamp(x, 0.f, 1.f); return x <= .0031308f ? 12.92f * x : 1.055f * std::pow(x, 1 / 2.4f) - .055f; }

thread_local const std::function<Color(const Color&)>* gMixColor = nullptr;
bool parseColor(const Token* tk, size_t n, size_t& used, Color& out) {
    Cur q(tk, tk + n); const Token& t = q.cur();
    auto done = [&] { used = q.p - tk; return true; };
    if (t.is(Tok::Hash)) {
        std::string h = t.s; int v[8]; size_t L = h.size();
        if (L != 3 && L != 4 && L != 6 && L != 8) return false;
        for (size_t i = 0; i < L; i++) { char c = h[i]; v[i] = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (v[i] < 0) return false; }
        if (L <= 4) out = Color::rgba(v[0] * 17, v[1] * 17, v[2] * 17, L == 4 ? v[3] * 17 : 255);
        else out = Color::rgba(v[0] * 16 + v[1], v[2] * 16 + v[3], v[4] * 16 + v[5], L == 8 ? v[6] * 16 + v[7] : 255);
        q.next(); return done();
    }
    if (t.is(Tok::Ident)) {
        std::string s = lower(t.s);
        static const std::unordered_map<std::string, SysColor> sys = {
            {"canvastext", SysColor::CanvasText}, {"canvas", SysColor::Canvas}, {"linktext", SysColor::Link}, {"accentcolor", SysColor::Accent},
            {"graytext", SysColor::SecondaryText}, {"field", SysColor::Field}, {"fieldtext", SysColor::FieldText}, {"buttonface", SysColor::ButtonFace},
            {"buttontext", SysColor::ButtonText}, {"highlight", SysColor::Selection}, {"buttonborder", SysColor::Separator},
            {"-w2n-separator", SysColor::Separator}, {"-w2n-placeholder", SysColor::Placeholder}, {"-w2n-fill", SysColor::Fill}, {"-w2n-error", SysColor::Error}};
        if (s == "transparent") out = Color();
        else if (s == "currentcolor") out = Color::current();
        else if (auto it = sys.find(s); it != sys.end()) out = Color::system(it->second);
        else {
            auto* e = std::end(kNamed); auto* it2 = std::lower_bound(std::begin(kNamed), e, s, [](auto& a, const std::string& b) { return b.compare(a.n) > 0; });
            if (it2 == e || s != it2->n) return false;
            out = Color::rgba(it2->v >> 16, (it2->v >> 8) & 255, it2->v & 255);
        }
        q.next(); return done();
    }
    if (t.is(Tok::Func)) {
        std::string f = lower(t.s);
        if (f == "color-mix") {  // color-mix(in espacio, color p%, color p%). srgb se mezcla en sRGB; los demás espacios, en Oklab
            Cur a = q.args(); if (!a.ident("in")) return false; bool srgb = a.cur().is(Tok::Ident) && lower(a.cur().s) == "srgb"; while (!a.end() && !a.cur().is(Tok::Comma)) { a.next(); a.ws(); } Color c[2]; float p[2] = {-1, -1};
            for (int i = 0; i < 2; i++) { if (!a.comma()) return false; if (a.cur().is(Tok::Pct)) { p[i] = a.cur().num / 100; a.next(); a.ws(); } size_t u = 0; if (!parseColor(a.p, a.e - a.p, u, c[i])) return false; a.p += u; a.ws(); if (!a.end() && a.cur().is(Tok::Pct)) { p[i] = a.cur().num / 100; a.next(); a.ws(); } }
            if (p[0] < 0 && p[1] < 0) p[0] = p[1] = .5f; else if (p[0] < 0) p[0] = 1 - p[1]; else if (p[1] < 0) p[1] = 1 - p[0]; float sum = p[0] + p[1], al = std::min(1.f, sum); if (sum <= 0) return false; p[0] /= sum; p[1] /= sum;
            if (gMixColor) for (auto& k : c) if (k.kind != Color::RGB && !k.transparent()) k = (*gMixColor)(k); if (c[0].kind != Color::RGB || c[1].kind != Color::RGB) { out = p[0] >= p[1] ? c[0] : c[1]; return done(); }  // currentcolor y los colores del sistema no se conocen al leer el CSS
            float v[2][4]; auto lin = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }; auto gam = [](float x) { return x <= .0031308f ? x * 12.92f : 1.055f * std::pow(x, 1 / 2.4f) - .055f; };
            for (int i = 0; i < 2; i++) { float r = c[i].r / 255.f, g = c[i].g / 255.f, b = c[i].b / 255.f; if (!srgb) { r = lin(r); g = lin(g); b = lin(b); float l = std::cbrt(.4122214708f * r + .5363325363f * g + .0514459929f * b), m = std::cbrt(.2119034982f * r + .6806995451f * g + .1073969566f * b), s2 = std::cbrt(.0883024619f * r + .2817188376f * g + .6299787005f * b); r = .2104542553f * l + .793617785f * m - .0040720468f * s2; g = 1.9779984951f * l - 2.428592205f * m + .4505937099f * s2; b = .0259040371f * l + .7827717662f * m - .808675766f * s2; } v[i][0] = r; v[i][1] = g; v[i][2] = b; v[i][3] = c[i].a / 255.f; }
            float A = v[0][3] * p[0] + v[1][3] * p[1], o[3]; for (int k = 0; k < 3; k++) o[k] = A > 0 ? (v[0][k] * v[0][3] * p[0] + v[1][k] * v[1][3] * p[1]) / A : 0; if (!srgb) { float l = o[0] + .3963377774f * o[1] + .2158037573f * o[2], m = o[0] - .1055613458f * o[1] - .0638541728f * o[2], s2 = o[0] - .0894841775f * o[1] - 1.291485548f * o[2]; l = l * l * l; m = m * m * m; s2 = s2 * s2 * s2; o[0] = gam(4.0767416621f * l - 3.3077115913f * m + .2309699292f * s2); o[1] = gam(-1.2684380046f * l + 2.6097574011f * m - .3413193965f * s2); o[2] = gam(-.0041960863f * l - .7034186147f * m + 1.707614701f * s2); }
            auto B = [](float x) { return (int)std::lround(std::min(1.f, std::max(0.f, x)) * 255); }; out = Color::rgba(B(o[0]), B(o[1]), B(o[2]), B(A * al)); return done();
        }
        if (f != "rgb" && f != "rgba" && f != "hsl" && f != "hsla" && f != "oklch" && f != "oklab" && f != "hwb") return false;
        Cur a = q.args(); float v[4] = {0, 0, 0, 1}; bool pct[4] = {}; int i = 0;
        while (!a.end() && i < 4) {
            const Token& k = a.cur();
            if (k.is(Tok::Num) || k.is(Tok::Pct)) { v[i] = k.num; pct[i] = k.is(Tok::Pct); i++; a.next(); }
            else if (k.is(Tok::Dim)) { std::string u = lower(k.s); v[i++] = u == "turn" ? k.num * 360 : u == "rad" ? k.num * 57.29578f : k.num; a.next(); }
            else if (k.ident("none")) { v[i++] = 0; a.next(); }
            else return false;
            if (a.cur().is(Tok::Comma) || a.cur().delim('/')) a.next();
        }
        if (i < 3 || !a.end()) return false;
        float al = pct[3] ? v[3] / 100 : v[3]; int A = u8(al * 255);
        if (f[0] == 'r') { for (int k = 0; k < 3; k++) if (pct[k]) v[k] *= 2.55f; out = Color::rgba(u8(v[0]), u8(v[1]), u8(v[2]), A); }
        else if (f[0] == 'h') {
            float h = std::fmod(std::fmod(v[0], 360) + 360, 360) / 360, s = std::clamp(v[1] / 100, 0.f, 1.f), l = std::clamp(v[2] / 100, 0.f, 1.f), r[3];
            if (f == "hwb") { float w = s, b = l; if (w + b > 1) { float k = w + b; w /= k; b /= k; } for (int k = 0; k < 3; k++) r[k] = hue2(0, 1, h + (1 - k) / 3.f) * (1 - w - b) + w; }
            else { float qq = l < .5f ? l * (1 + s) : l + s - l * s, p = 2 * l - qq; for (int k = 0; k < 3; k++) r[k] = hue2(p, qq, h + (1 - k) / 3.f); }
            out = Color::rgba(u8(r[0] * 255), u8(r[1] * 255), u8(r[2] * 255), A);
        } else {
            float L = pct[0] ? v[0] / 100 : v[0], aa, bb;
            if (f == "oklch") { float C = pct[1] ? v[1] * .004f : v[1], H = v[2] * 0.01745329f; aa = C * std::cos(H); bb = C * std::sin(H); }
            else { aa = pct[1] ? v[1] * .004f : v[1]; bb = pct[2] ? v[2] * .004f : v[2]; }
            float l = L + .3963377774f * aa + .2158037573f * bb, m = L - .1055613458f * aa - .0638541728f * bb, s = L - .0894841775f * aa - 1.291485548f * bb;
            l = l * l * l; m = m * m * m; s = s * s * s;
            out = Color::rgba(u8(255 * gam(4.0767416621f * l - 3.3077115913f * m + .2309699292f * s)), u8(255 * gam(-1.2684380046f * l + 2.6097574011f * m - .3413193965f * s)),
                              u8(255 * gam(-.0041960863f * l - .7034186147f * m + 1.707614701f * s)), A);
        }
        return done();
    }
    return false;
}
bool parseColorString(std::string_view s, Color& out) { Tokens t = tokenizeCss(s); size_t u = 0; return parseColor(t.data(), t.size(), u, out) && u == t.size(); }
static bool qColor(Cur& q, Color& c) { size_t u = 0; if (!parseColor(q.p, q.e - q.p, u, c)) return false; q.p += u; q.ws(); return true; }

// ================================================================ interpolación
static float mix(float a, float b, float t) { return a + (b - a) * t; }
static void lerpV(float& o, float a, float b, float t) { o = mix(a, b, t); }
static void lerpV(int& o, int a, int b, float t) { o = (int)std::lround(mix(a, b, t)); }
static void lerpV(Color& o, const Color& a, const Color& b, float t) {
    if (a.kind != Color::RGB || b.kind != Color::RGB) { o = t < .5f ? a : b; return; }  // el motor resuelve antes los colores del sistema
    float aa = a.a / 255.f, ba = b.a / 255.f, A = mix(aa, ba, t);                        // interpolación con alfa premultiplicado
    if (A <= 0) { o = Color(); return; }
    auto ch = [&](int x, int y) { return u8(mix(x * aa, y * ba, t) / A); };
    o = Color::rgba(ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b), u8(A * 255));
}
static void lerpV(Length& o, const Length& a, const Length& b, float t) {
    bool A = a.kind == Length::Fixed || a.kind == Length::Expr, B = b.kind == Length::Fixed || b.kind == Length::Expr;
    if (!A || !B) { o = t < .5f ? a : b; return; }
    if (a.kind == Length::Fixed && b.kind == Length::Fixed) { o = Length::fixed(mix(a.px, b.px, t)); o.pct = mix(a.pct, b.pct, t); return; }
    auto ex = [](const Length& l, float k) { CalcExpr e; if (l.kind == Length::Fixed) { e.px = l.px; e.pct = l.pct; } else e = *l.expr; CalcExpr m; m.op = CalcExpr::Mul; m.k = k; m.args = {e}; return m; };
    CalcExpr e; e.op = CalcExpr::Add; e.args = {ex(a, 1 - t), ex(b, t)}; o = Length::of(Length::Expr); o.expr = std::make_shared<CalcExpr>(e);
}
static void lerpV(std::vector<Shadow>& o, const std::vector<Shadow>& a, const std::vector<Shadow>& b, float t);
static float filterNone(uint8_t k) { return k == Filter::Brightness || k == Filter::Contrast || k == Filter::Opacity || k == Filter::Saturate ? 1.f : 0.f; }
static void lerpV(std::vector<Filter>& o, const std::vector<Filter>& a, const std::vector<Filter>& b, float t) {
    size_t n = std::max(a.size(), b.size()); std::vector<Filter> r(n); for (size_t i = 0; i < n; i++) if (i < a.size() && i < b.size() && a[i].k != b[i].k) { o = t < .5f ? a : b; return; }
    for (size_t i = 0; i < n; i++) { const Filter& k = i < a.size() ? a[i] : b[i]; r[i].k = k.k; float z = filterNone(k.k), x = i < a.size() ? a[i].v : z, y = i < b.size() ? b[i].v : z; r[i].v = x + (y - x) * t; if (k.k == Filter::Drop) { std::vector<Shadow> q; Shadow e; e.color = Color(); lerpV(q, {i < a.size() ? a[i].s : e}, {i < b.size() ? b[i].s : e}, t); r[i].s = q[0]; } } o = r;
}
static void lerpV(std::vector<Shadow>& o, const std::vector<Shadow>& a, const std::vector<Shadow>& b, float t) {
    size_t n = std::max(a.size(), b.size()); std::vector<Shadow> r(n);
    for (size_t i = 0; i < n; i++) {
        Shadow z; z.color = Color(); Shadow x = i < a.size() ? a[i] : z, y = i < b.size() ? b[i] : z;
        if (i >= a.size()) x.inset = y.inset; if (i >= b.size()) y.inset = x.inset;
        if (x.inset != y.inset) { o = t < .5f ? a : b; return; }
        r[i].x = mix(x.x, y.x, t); r[i].y = mix(x.y, y.y, t); r[i].blur = mix(x.blur, y.blur, t); r[i].spread = mix(x.spread, y.spread, t); r[i].inset = x.inset; lerpV(r[i].color, x.color, y.color, t);
    }
    o = std::move(r);
}
static void lerpV(std::vector<TransformOp>& o, const std::vector<TransformOp>& a, const std::vector<TransformOp>& b, float t) {
    size_t n = std::max(a.size(), b.size()); std::vector<TransformOp> r(n);
    for (size_t i = 0; i < n; i++) {
        auto id = [](const TransformOp& m) { TransformOp z; z.k = m.k; z.x = z.y = Length::fixed(0); if (m.k == TransformOp::Scale) z.a = z.b = 1; return z; };
        TransformOp x = i < a.size() ? a[i] : id(b[i]), y = i < b.size() ? b[i] : id(a[i]);
        if (x.k != y.k) { o = t < .5f ? a : b; return; }
        r[i].k = x.k; lerpV(r[i].x, x.x, y.x, t); lerpV(r[i].y, x.y, y.y, t); r[i].a = mix(x.a, y.a, t); r[i].b = mix(x.b, y.b, t);
        for (int k = 0; k < 6; k++) r[i].m[k] = mix(x.m[k], y.m[k], t);
    }
    o = std::move(r);
}
template <class T> static void lerpV(T& o, const T& a, const T& b, float t) { o = t < .5f ? a : b; }

float Easing::at(float t) const {
    if (t <= 0) return 0; if (t >= 1) return 1;
    if (k == Steps) return std::min(1.f, (std::floor(t * steps) + (jumpStart ? 1 : 0)) / steps);
    auto bz = [](float p1, float p2, float u) { float v = 1 - u; return 3 * v * v * u * p1 + 3 * v * u * u * p2 + u * u * u; };
    float lo = 0, hi = 1, u = t;
    for (int i = 0; i < 24; i++) { float x = bz(x1, x2, u); if (std::fabs(x - t) < 1e-5f) break; if (x < t) lo = u; else hi = u; u = (lo + hi) / 2; }
    return bz(y1, y2, u);
}

// ================================================================ parsers por propiedad
#define P(...) [](Style& s, const Tokens& v, ParseCtx& c) -> bool { Cur q(v); (void)c; (void)s; __VA_ARGS__ return q.end(); }
template <class E> struct KW { const char* n; E v; };
template <class E, size_t N> static bool kw(Cur& q, const KW<E> (&t)[N], E& out) { for (auto& k : t) if (q.ident(k.n)) { out = k.v; return true; } return false; }

static const KW<Align> kAlign[] = {{"normal", Align::Normal}, {"auto", Align::Auto}, {"start", Align::Start}, {"flex-start", Align::Start}, {"self-start", Align::Start}, {"left", Align::Start},
    {"end", Align::End}, {"flex-end", Align::End}, {"self-end", Align::End}, {"right", Align::End}, {"center", Align::Center}, {"stretch", Align::Stretch}, {"baseline", Align::Baseline},
    {"space-between", Align::SpaceBetween}, {"space-around", Align::SpaceAround}, {"space-evenly", Align::SpaceEvenly}};
static bool pAlign(Cur& q, Align& a) { q.ident("safe") || q.ident("unsafe") || q.ident("first"); return kw(q, kAlign, a); }
static bool pSize(Cur& q, Style& s, ParseCtx& c, Length& l, bool allowNone) {
    if (q.ident("auto")) { l = Length(); return true; }
    if (allowNone && q.ident("none")) { l = Length::of(Length::None); return true; }
    if (q.ident("min-content")) { l = Length::of(Length::MinContent); return true; }
    if (q.ident("max-content")) { l = Length::of(Length::MaxContent); return true; }
    if (q.ident("fit-content")) { l = Length::of(Length::FitContent); return true; }
    return parseLen(q, s, c, l) && !(l.kind == Length::Fixed && l.pct == 0 && l.px < 0);
}
static bool pLenAuto(Cur& q, Style& s, ParseCtx& c, Length& l) { if (q.ident("auto")) { l = Length(); return true; } return parseLen(q, s, c, l); }
static bool pBorderW(Cur& q, Style& s, ParseCtx& c, float& w) {
    if (q.ident("thin")) { w = 1; return true; } if (q.ident("medium")) { w = 3; return true; } if (q.ident("thick")) { w = 5; return true; }
    Length l; if (!parseLen(q, s, c, l) || l.hasPct() || l.px < 0) return false;
    w = l.px > 0 && l.px < 1 ? 1 : std::floor(l.px); return true;  // como los navegadores: ancho entero, mínimo 1
}
static const KW<BorderStyle> kBS[] = {{"none", BorderStyle::None}, {"hidden", BorderStyle::None}, {"solid", BorderStyle::Solid}, {"dashed", BorderStyle::Dashed}, {"dotted", BorderStyle::Dotted}, {"double", BorderStyle::Double}};
static const KW<Overflow> kOv[] = {{"visible", Overflow::Visible}, {"hidden", Overflow::Hidden}, {"clip", Overflow::Hidden}, {"scroll", Overflow::Scroll}, {"auto", Overflow::Auto}};

static bool pTime(Cur& q, float& ms) { const Token& t = q.cur(); if (!t.is(Tok::Dim)) return false; if (ieq(t.s, "s")) ms = t.num * 1000; else if (ieq(t.s, "ms")) ms = t.num; else return false; q.next(); return true; }
static bool pEase(Cur& q, Easing& e) {
    auto b = [&](float a, float b, float c, float d) { e = Easing(); e.x1 = a; e.y1 = b; e.x2 = c; e.y2 = d; return true; };
    if (q.ident("linear")) return b(0, 0, 1, 1); if (q.ident("ease")) return b(.25f, .1f, .25f, 1); if (q.ident("ease-in")) return b(.42f, 0, 1, 1);
    if (q.ident("ease-out")) return b(0, 0, .58f, 1); if (q.ident("ease-in-out")) return b(.42f, 0, .58f, 1);
    if (q.ident("step-start")) { e.k = Easing::Steps; e.steps = 1; e.jumpStart = true; return true; }
    if (q.ident("step-end")) { e.k = Easing::Steps; e.steps = 1; e.jumpStart = false; return true; }
    if (q.cur().func("cubic-bezier")) { Cur a = q.args(); float v[4]; for (int i = 0; i < 4; i++) { if (!a.cur().is(Tok::Num)) return false; v[i] = a.cur().num; a.next(); a.comma(); } return a.end() && b(v[0], v[1], v[2], v[3]); }
    if (q.cur().func("steps")) { Cur a = q.args(); if (!a.cur().is(Tok::Num) || a.cur().num < 1) return false; e.k = Easing::Steps; e.steps = (int)a.cur().num; a.next(); a.comma(); e.jumpStart = a.ident("start") || a.ident("jump-start"); if (!a.end()) a.next(); return a.end(); }
    return false;
}
static bool pTrack(Cur& q, Style& s, ParseCtx& c, TrackSize& t) {
    t = TrackSize();
    auto one = [&](Cur& k, Length& l, float* fr) {
        if (k.cur().is(Tok::Dim) && ieq(k.cur().s, "fr")) { if (!fr) return false; *fr = k.cur().num; k.next(); return true; }
        return pSize(k, s, c, l, false);
    };
    if (q.cur().func("minmax")) { Cur a = q.args(); if (!one(a, t.min, nullptr) || !a.comma() || !one(a, t.max, &t.fr)) return false; return a.end(); }
    if (q.cur().func("fit-content")) { Cur a = q.args(); t.fitContent = true; return parseLen(a, s, c, t.max) && a.end(); }
    if (!one(q, t.min, &t.fr)) return false;
    t.max = t.min; return true;  // con fr: min = auto, igual que minmax(auto, Nfr)
}
static bool pTracks(Cur& q, Style& s, ParseCtx& c, TrackList& L) {
    L = TrackList(); if (q.ident("none")) return true;
    auto names = [&](Cur& k, std::vector<TrackSize>& dst) { while (k.cur().is(Tok::LBracket)) { k.next(); while (!k.end() && !k.cur().is(Tok::RBracket)) { L.names.push_back({k.cur().s, (int)dst.size() + 1}); k.next(); } k.next(); } };
    while (!q.end()) {
        names(q, L.tracks); if (q.end()) break;
        if (q.cur().func("repeat")) {
            Cur a = q.args(); int n = 0; bool fill = false, fit = false;
            if (a.ident("auto-fill")) fill = true; else if (a.ident("auto-fit")) fit = true; else if (a.cur().is(Tok::Num) && a.cur().num >= 1) { n = (int)std::min(a.cur().num, 1000.f); a.next(); } else return false;
            if (!a.comma()) return false;
            if (fill || fit) {
                if (L.autoIndex >= 0) return false; L.autoIndex = (int)L.tracks.size(); L.autoFit = fit;
                while (!a.end()) { TrackSize t; if (!pTrack(a, s, c, t)) return false; L.autoTracks.push_back(t); }
                if (L.autoTracks.empty()) return false;
            } else for (int i = 0; i < n; i++) { Cur b = a; while (!b.end()) { names(b, L.tracks); if (b.end()) break; TrackSize t; if (!pTrack(b, s, c, t)) return false; L.tracks.push_back(t); } }
            continue;
        }
        TrackSize t; if (!pTrack(q, s, c, t)) return false; L.tracks.push_back(t);
    }
    return true;
}
static bool pLine(Cur& q, GridLine& g) {
    g = GridLine(); if (q.ident("auto")) return true;
    if (q.ident("span")) { g.k = GridLine::Span; if (q.cur().is(Tok::Num)) { g.n = std::max(1, (int)q.cur().num); q.next(); return true; } return false; }
    if (q.cur().is(Tok::Num)) { g.k = GridLine::Line; g.n = (int)q.cur().num; q.next(); if (q.ident("span")) g.k = GridLine::Span; return g.n != 0; }
    if (q.cur().is(Tok::Ident)) { g.k = GridLine::Name; g.name = q.cur().s; q.next(); return true; }
    return false;
}
static bool pAngle(Cur& q, float& deg) {
    const Token& t = q.cur(); if (t.is(Tok::Num) && t.num == 0) { deg = 0; q.next(); return true; } if (!t.is(Tok::Dim)) return false;
    std::string u = lower(t.s); if (u == "deg") deg = t.num; else if (u == "rad") deg = t.num * 57.2957795f; else if (u == "turn") deg = t.num * 360; else if (u == "grad") deg = t.num * .9f; else return false; q.next(); return true;
}
static bool pGradient(Cur& q, Gradient& g) {
    g.radial = q.cur().func("radial-gradient"); if (!g.radial && !q.cur().func("linear-gradient")) return false;
    Cur a = q.args();
    if (g.radial) { const Token* sv = a.p; Color t; if (!qColor(a, t)) { while (!a.end() && !a.cur().is(Tok::Comma)) a.next(); if (!a.comma()) return false; } else a.p = sv; }
    else if (pAngle(a, g.angle)) { if (!a.comma()) return false; }
    else if (a.ident("to")) {
        bool top = false, r = false, b = false, l = false;
        for (;;) { if (a.ident("top")) top = true; else if (a.ident("right")) r = true; else if (a.ident("bottom")) b = true; else if (a.ident("left")) l = true; else break; }
        g.angle = top ? (r ? 45 : l ? 315 : 0) : b ? (r ? 135 : l ? 225 : 180) : r ? 90 : 270; if (!a.comma()) return false;
    }
    while (!a.end()) { GradientStop s; if (!qColor(a, s.color)) return false; if (a.cur().is(Tok::Pct)) { s.pos = a.cur().num / 100; a.next(); } g.stops.push_back(s); if (!a.end() && !a.comma()) return false; }
    if (g.stops.size() < 2) return false;
    if (!def(g.stops[0].pos)) g.stops[0].pos = 0; if (!def(g.stops.back().pos)) g.stops.back().pos = 1;
    for (size_t i = 1; i + 1 < g.stops.size(); i++) if (!def(g.stops[i].pos)) { size_t j = i; while (!def(g.stops[j].pos)) j++; float a0 = g.stops[i - 1].pos, st = (g.stops[j].pos - a0) / (j - i + 1); for (size_t k = i; k < j; k++) g.stops[k].pos = a0 + st * (k - i + 1); }
    return true;
}
static bool pShadow(Cur& q, Style& s, ParseCtx& c, std::vector<Shadow>& out) {
    out.clear(); if (q.ident("none")) return true;
    do {
        Shadow h; float v[4] = {0, 0, 0, 0}; int n = 0; bool col = false;
        while (!q.end() && !q.cur().is(Tok::Comma)) {
            Length l; if (q.ident("inset")) h.inset = true; else if (n < 4 && parseLen(q, s, c, l)) v[n++] = l.px; else if (!col && qColor(q, h.color)) col = true; else return false;
        }
        if (n < 2) return false; h.x = v[0]; h.y = v[1]; h.blur = v[2]; h.spread = v[3]; out.push_back(h);
    } while (q.comma());
    return true;
}
static bool pFilter(Cur& q, Style& s, ParseCtx& c, std::vector<Filter>& out) {
    out.clear(); if (q.ident("none")) return true;
    while (!q.end()) {
        if (!q.cur().is(Tok::Func)) return false; std::string f = lower(q.cur().s); Cur a = q.args(); Filter r; static const char* n[] = {"blur", "brightness", "contrast", "grayscale", "hue-rotate", "invert", "opacity", "saturate", "sepia", "drop-shadow"}; int k = -1; for (int i = 0; i < 10; i++) if (f == n[i]) k = i; if (k < 0) return false; r.k = (uint8_t)k;
        if (k == Filter::Drop) { std::vector<Shadow> v; if (!pShadow(a, s, c, v) || v.size() != 1 || v[0].spread || v[0].inset) return false; r.s = v[0]; }
        else if (k == Filter::Blur) { Length l; if (!a.end()) { if (!parseLen(a, s, c, l) || l.px < 0) return false; r.v = l.px; } }
        else if (k == Filter::Hue) { if (!a.end()) { const Token& t = a.cur(); std::string u = lower(t.s); if (t.is(Tok::Num) && t.num == 0) r.v = 0; else if (!t.is(Tok::Dim)) return false; else r.v = u == "deg" ? t.num : u == "rad" ? t.num * 57.29578f : u == "turn" ? t.num * 360 : u == "grad" ? t.num * .9f : NAN; if (std::isnan(r.v)) return false; a.next(); } }
        else { r.v = 1; if (!a.end()) { float v; if (a.cur().is(Tok::Pct)) { v = a.cur().num / 100; a.next(); } else if (!parseNum(a, s, c, v)) return false; if (v < 0) return false; r.v = k == Filter::Gray || k == Filter::Invert || k == Filter::Opacity || k == Filter::Sepia ? std::min(1.f, v) : v; } }
        if (!a.end()) return false; out.push_back(r);
    }
    return !out.empty();
}
std::vector<FilterStage> filterStages(const std::vector<Filter>& f) {
    std::vector<FilterStage> r; auto mul = [&](const float (&m)[20]) { if (r.empty() || !r.back().color) { FilterStage s; s.color = true; for (int i = 0; i < 4; i++) s.m[i * 6] = 1; r.push_back(s); } float o[20]; const float* a = r.back().m; for (int i = 0; i < 4; i++) for (int j = 0; j < 5; j++) { o[i * 5 + j] = j == 4 ? m[i * 5 + 4] : 0; for (int k = 0; k < 4; k++) o[i * 5 + j] += m[i * 5 + k] * a[k * 5 + j]; } std::copy(o, o + 20, r.back().m); };
    for (auto& x : f) { float v = x.v, i = 1 - v; switch (x.k) {
        case Filter::Blur: if (v > 0) { FilterStage s; s.blur = v; r.push_back(s); } break; case Filter::Drop: { FilterStage s; s.drop = x.s; s.blur = -1; r.push_back(s); break; }
        case Filter::Brightness: mul({v, 0, 0, 0, 0, 0, v, 0, 0, 0, 0, 0, v, 0, 0, 0, 0, 0, 1, 0}); break; case Filter::Contrast: { float o = .5f - .5f * v; mul({v, 0, 0, 0, o, 0, v, 0, 0, o, 0, 0, v, 0, o, 0, 0, 0, 1, 0}); break; }
        case Filter::Gray: mul({.2126f + .7874f * i, .7152f - .7152f * i, .0722f - .0722f * i, 0, 0, .2126f - .2126f * i, .7152f + .2848f * i, .0722f - .0722f * i, 0, 0, .2126f - .2126f * i, .7152f - .7152f * i, .0722f + .9278f * i, 0, 0, 0, 0, 0, 1, 0}); break;
        case Filter::Sepia: mul({.393f + .607f * i, .769f - .769f * i, .189f - .189f * i, 0, 0, .349f - .349f * i, .686f + .314f * i, .168f - .168f * i, 0, 0, .272f - .272f * i, .534f - .534f * i, .131f + .869f * i, 0, 0, 0, 0, 0, 1, 0}); break;
        case Filter::Saturate: mul({.213f + .787f * v, .715f - .715f * v, .072f - .072f * v, 0, 0, .213f - .213f * v, .715f + .285f * v, .072f - .072f * v, 0, 0, .213f - .213f * v, .715f - .715f * v, .072f + .928f * v, 0, 0, 0, 0, 0, 1, 0}); break;
        case Filter::Hue: { float a = v * 3.14159265f / 180, c = std::cos(a), n = std::sin(a); mul({.213f + c * .787f - n * .213f, .715f - c * .715f - n * .715f, .072f - c * .072f + n * .928f, 0, 0, .213f - c * .213f + n * .143f, .715f + c * .285f + n * .140f, .072f - c * .072f - n * .283f, 0, 0, .213f - c * .213f - n * .787f, .715f - c * .715f + n * .715f, .072f + c * .928f + n * .072f, 0, 0, 0, 0, 0, 1, 0}); break; }
        case Filter::Invert: { float k = 1 - 2 * v; mul({k, 0, 0, 0, v, 0, k, 0, 0, v, 0, 0, k, 0, v, 0, 0, 0, 1, 0}); break; } case Filter::Opacity: mul({1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, v, 0}); break; } }
    return r;
}
static bool pTransform(Cur& q, Style& s, ParseCtx& c, std::vector<TransformOp>& out) {
    out.clear(); if (q.ident("none")) return true;
    while (!q.end()) {
        if (!q.cur().is(Tok::Func)) return false; std::string f = lower(q.cur().s); Cur a = q.args(); TransformOp o; o.x = o.y = Length::fixed(0);
        if (f == "translate" || f == "translatex" || f == "translatey" || f == "translate3d") {
            if (f == "translatey") { if (!parseLen(a, s, c, o.y)) return false; } else { if (!parseLen(a, s, c, o.x)) return false; if (f != "translatex" && a.comma() && !parseLen(a, s, c, o.y)) return false; if (f == "translate3d") { if (!a.comma()) return false; a.next(); } }
        } else if (f == "scale" || f == "scalex" || f == "scaley") {
            o.k = TransformOp::Scale; float v; auto n = [&](float& r) { if (a.cur().is(Tok::Pct)) { r = a.cur().num / 100; a.next(); return true; } return parseNum(a, s, c, r); };
            if (!n(v)) return false; o.a = f == "scaley" ? 1 : v; o.b = f == "scalex" ? 1 : v; if (f == "scale" && a.comma() && !n(o.b)) return false;
        } else if (f == "rotate" || f == "rotatez") { o.k = TransformOp::Rotate; if (!pAngle(a, o.a)) return false; }
        else if (f == "skewx") { o.k = TransformOp::SkewX; if (!pAngle(a, o.a)) return false; }
        else if (f == "skewy") { o.k = TransformOp::SkewY; if (!pAngle(a, o.a)) return false; }
        else if (f == "matrix") { o.k = TransformOp::Matrix; for (int i = 0; i < 6; i++) { if (!parseNum(a, s, c, o.m[i])) return false; a.comma(); } }
        else return false;
        if (!a.end()) return false; out.push_back(o);
    }
    return !out.empty();
}
static bool pTransition(Cur& q, std::vector<Transition>& out) {
    out.clear(); if (q.ident("none")) return true;
    do { Transition t; int n = 0;
        while (!q.end() && !q.cur().is(Tok::Comma)) { float ms; if (pTime(q, ms)) { (n++ ? t.delay : t.dur) = ms; } else if (pEase(q, t.ease)) {} else if (q.cur().is(Tok::Ident)) { t.prop = lower(q.cur().s); q.next(); } else return false; }
        out.push_back(t); } while (q.comma());
    return true;
}
static bool pAnimation(Cur& q, std::vector<Animation>& out) {
    out.clear(); if (q.ident("none")) return true;
    do { Animation t; int n = 0; t.name.clear();
        while (!q.end() && !q.cur().is(Tok::Comma)) { float ms;
            if (pTime(q, ms)) (n++ ? t.delay : t.dur) = ms; else if (pEase(q, t.ease)) {} else if (q.ident("infinite")) t.iter = INFINITY; else if (q.cur().is(Tok::Num)) { t.iter = q.cur().num; q.next(); }
            else if (q.ident("normal")) {} else if (q.ident("reverse")) t.reverse = true; else if (q.ident("alternate")) t.alternate = true; else if (q.ident("alternate-reverse")) t.alternate = t.reverse = true;
            else if (q.ident("forwards")) t.fillFwd = true; else if (q.ident("backwards")) t.fillBack = true; else if (q.ident("both")) t.fillFwd = t.fillBack = true; else if (q.ident("paused")) t.paused = true; else if (q.ident("running")) {}
            else if (q.cur().is(Tok::Ident) || q.cur().is(Tok::String)) { t.name = q.cur().s; q.next(); } else return false; }
        if (t.name.empty()) t.name = "none"; out.push_back(t); } while (q.comma());
    return true;
}
// Listas de animation-*/transition-*: cada valor se reparte de forma cíclica.
template <class T, class F> static bool spread(Cur& q, std::vector<T>& v, bool names, F f) {
    std::vector<T> got; do { T t; if (!f(q, t)) return false; got.push_back(t); } while (q.comma());
    if (names) { auto old = v; v.resize(got.size()); for (size_t i = 0; i < v.size(); i++) if (!old.empty()) v[i] = old[i % old.size()]; } else if (v.empty()) v.resize(got.size());
    for (size_t i = 0; i < v.size(); i++) f(q, v[i], got[i % got.size()]);
    return true;
}
#define SPREAD(field, member, names, parseExpr) P({ using T = std::decay_t<decltype(s.field[0])>; struct F { bool operator()(Cur& q, T& t) { return parseExpr; } void operator()(Cur&, T& d, const T& x) { d.member = x.member; } }; if (!spread(q, s.field, names, F{})) return false; })
static bool anyIdent(Cur& q, std::string& o) { if (!q.cur().is(Tok::Ident) && !q.cur().is(Tok::String)) return false; o = q.cur().s; q.next(); return true; }

static std::string rest(Cur& q) { std::string r = tokensToString(Tokens(q.p, q.e)); q.p = q.e; while (!r.empty() && r.back() == ' ') r.pop_back(); return r; }
template <auto Get> struct Acc {
    static void copy(Style& d, const Style& s) { Get(d) = Get(const_cast<Style&>(s)); }
    static bool eq(const Style& a, const Style& b) { return Get(const_cast<Style&>(a)) == Get(const_cast<Style&>(b)); }
    static void lerp(Style& o, const Style& a, const Style& b, float t) { lerpV(Get(o), Get(const_cast<Style&>(a)), Get(const_cast<Style&>(b)), t); }
};
#define A(field) [](Style& s) -> auto& { return s.field; }
#define DEF(name, inh, phase, field, ...) {name, inh, phase, __VA_ARGS__, Acc<A(field)>::copy, Acc<A(field)>::eq, Acc<A(field)>::lerp}
#define KWP(field, ...) P({ using E = decltype(s.field); static const KW<E> k[] = {__VA_ARGS__}; if (!kw(q, k, s.field)) return false; })
#define SIDE4(base, field, ...) DEF(base "-top", false, 1, field[0], P({ auto& o = s.field[0]; __VA_ARGS__ })), DEF(base "-right", false, 1, field[1], P({ auto& o = s.field[1]; __VA_ARGS__ })), \
    DEF(base "-bottom", false, 1, field[2], P({ auto& o = s.field[2]; __VA_ARGS__ })), DEF(base "-left", false, 1, field[3], P({ auto& o = s.field[3]; __VA_ARGS__ }))
#define SIDEB(suf, field, ...) DEF("border-top-" suf, false, 1, field[0], P({ auto& o = s.field[0]; __VA_ARGS__ })), DEF("border-right-" suf, false, 1, field[1], P({ auto& o = s.field[1]; __VA_ARGS__ })), \
    DEF("border-bottom-" suf, false, 1, field[2], P({ auto& o = s.field[2]; __VA_ARGS__ })), DEF("border-left-" suf, false, 1, field[3], P({ auto& o = s.field[3]; __VA_ARGS__ }))

const std::vector<PropDef>& props() {
    static const std::vector<PropDef> t = {
        // --- fase 0: fuente
        DEF("font-size", true, 0, fontSize, P({
            static const KW<float> k[] = {{"xx-small", 9.f / 16}, {"x-small", 10.f / 16}, {"small", 13.f / 16}, {"medium", 1}, {"large", 18.f / 16}, {"x-large", 1.5f}, {"xx-large", 2}, {"xxx-large", 3}};
            float base = c.parent ? c.parent->fontSize : 16, f; Length l;  // en <html>, % y em parten de 16 px, como en los navegadores
            if (q.ident("larger")) s.fontSize = base * 1.2f; else if (q.ident("smaller")) s.fontSize = base / 1.2f; else if (kw(q, k, f)) s.fontSize = f * c.env->systemFontSize;
            else { if (!parseLen(q, s, c, l, true)) return false; float v = l.resolve(base); if (!(v >= 0)) return false; s.fontSize = v; } })),
        DEF("font-family", true, 0, fontFamily, P({
            std::vector<std::string> f; do { std::string n; if (q.cur().is(Tok::String)) { n = q.cur().s; q.next(); } else while (q.cur().is(Tok::Ident)) { n += (n.empty() ? "" : " ") + q.cur().s; q.next(); } if (n.empty()) return false; f.push_back(n); } while (q.comma()); s.fontFamily = f; })),
        DEF("font-weight", true, 0, fontWeight, P({
            int pw = c.parent ? c.parent->fontWeight : 400;
            if (q.ident("normal")) s.fontWeight = 400; else if (q.ident("bold")) s.fontWeight = 700; else if (q.ident("bolder")) s.fontWeight = pw < 350 ? 400 : pw < 550 ? 700 : 900;
            else if (q.ident("lighter")) s.fontWeight = pw < 550 ? 100 : pw < 750 ? 400 : 700; else { float n; if (!parseNum(q, s, c, n) || n < 1 || n > 1000) return false; s.fontWeight = (int)n; } })),
        DEF("font-style", true, 0, italic, KWP(italic, {"normal", false}, {"italic", true}, {"oblique", true})),
        DEF("color", true, 0, color, P({ Color k; if (!qColor(q, k)) return false; if (k.kind == Color::Current) { if (c.parent) s.color = c.parent->color; } else s.color = k; })),
        // --- texto
        {"line-height", true, 1, P({ float n; Length l; if (q.ident("normal")) { s.lineHeight = 0; s.lineHeightNumber = false; }
              else if (!isMath(q.cur()) && q.cur().is(Tok::Num)) { n = q.cur().num; if (n < 0) return false; q.next(); s.lineHeight = n; s.lineHeightNumber = true; } else { if (!parseLen(q, s, c, l)) return false; s.lineHeight = l.resolve(s.fontSize); s.lineHeightNumber = false; } }),
         [](Style& d, const Style& s) { d.lineHeight = s.lineHeight; d.lineHeightNumber = s.lineHeightNumber; }, [](const Style& a, const Style& b) { return a.lineHeight == b.lineHeight && a.lineHeightNumber == b.lineHeightNumber; },
         [](Style& o, const Style& a, const Style& b, float t) { if (a.lineHeightNumber == b.lineHeightNumber && a.lineHeight && b.lineHeight) { o.lineHeight = mix(a.lineHeight, b.lineHeight, t); o.lineHeightNumber = a.lineHeightNumber; } else { auto& x = t < .5f ? a : b; o.lineHeight = x.lineHeight; o.lineHeightNumber = x.lineHeightNumber; } }},
        DEF("letter-spacing", true, 1, letterSpacing, P({ Length l; if (q.ident("normal")) s.letterSpacing = 0; else { if (!parseLen(q, s, c, l)) return false; s.letterSpacing = l.px; } })),
        DEF("text-align", true, 1, textAlign, KWP(textAlign, {"start", TextAlign::Start}, {"left", TextAlign::Left}, {"right", TextAlign::Right}, {"center", TextAlign::Center}, {"justify", TextAlign::Justify}, {"end", TextAlign::End}, {"-webkit-center", TextAlign::Center})),
        DEF("text-transform", true, 1, textTransform, KWP(textTransform, {"none", TextTransform::None}, {"uppercase", TextTransform::Upper}, {"lowercase", TextTransform::Lower}, {"capitalize", TextTransform::Capitalize})),
        DEF("white-space", true, 1, whiteSpace, KWP(whiteSpace, {"normal", WhiteSpace::Normal}, {"nowrap", WhiteSpace::NoWrap}, {"pre", WhiteSpace::Pre}, {"pre-wrap", WhiteSpace::PreWrap}, {"break-spaces", WhiteSpace::PreWrap}, {"pre-line", WhiteSpace::PreLine})),
        DEF("overflow-wrap", true, 1, overflowWrap, KWP(overflowWrap, {"normal", OverflowWrap::Normal}, {"break-word", OverflowWrap::BreakWord}, {"anywhere", OverflowWrap::Anywhere})),
        DEF("list-style-type", true, 1, listStyle, KWP(listStyle, {"disc", ListStyle::Disc}, {"circle", ListStyle::Circle}, {"square", ListStyle::Square}, {"decimal", ListStyle::Decimal}, {"none", ListStyle::None})),
        DEF("cursor", true, 1, cursor, KWP(cursor, {"auto", Cursor::Auto}, {"default", Cursor::Default}, {"pointer", Cursor::Pointer}, {"text", Cursor::Text}, {"move", Cursor::Move}, {"not-allowed", Cursor::NotAllowed}, {"crosshair", Cursor::Crosshair}, {"grab", Cursor::Grab}, {"grabbing", Cursor::Grab}, {"col-resize", Cursor::ColResize}, {"ew-resize", Cursor::ColResize}, {"row-resize", Cursor::RowResize}, {"ns-resize", Cursor::RowResize}, {"none", Cursor::None})),
        DEF("touch-action", false, 1, touchAction, P({ s.touchAction = 0; if (q.ident("none") || q.ident("pinch-zoom")) s.touchAction = 1; else { bool x = false, y = false, all = false; while (!q.end()) { if (q.ident("pan-y") || q.ident("pan-up") || q.ident("pan-down")) y = true; else if (q.ident("pan-x") || q.ident("pan-left") || q.ident("pan-right")) x = true; else if (q.ident("auto") || q.ident("manipulation")) all = true; else if (!q.ident("pinch-zoom")) return false; } s.touchAction = all || (x && y) ? 0 : y ? 2 : 3; } })),
#define SVGP(name) {name, true, 1, P({ std::string v; for (; !q.end(); q.next()) v += (v.empty() ? "" : " ") + tokensToString({q.cur()}); auto m = s.svg ? std::make_shared<std::map<std::string, std::string>>(*s.svg) : std::make_shared<std::map<std::string, std::string>>(); (*m)[name] = v; s.svg = m; }), [](Style& d, const Style& s) { d.svg = s.svg; }, [](const Style& a, const Style& b) { return a.svg == b.svg || (a.svg && b.svg && *a.svg == *b.svg); }, nullptr}
        SVGP("fill"), SVGP("stroke"), SVGP("stroke-width"), SVGP("stroke-linecap"), SVGP("stroke-linejoin"), SVGP("stroke-miterlimit"), SVGP("stroke-dasharray"), SVGP("stroke-dashoffset"), SVGP("fill-rule"), SVGP("clip-rule"), SVGP("fill-opacity"), SVGP("stroke-opacity"), SVGP("text-anchor"), SVGP("dominant-baseline"), SVGP("paint-order"), SVGP("vector-effect"),
        DEF("accent-color", true, 1, accentColor, P({ if (q.ident("auto")) s.accentColor = Color::system(SysColor::Accent); else if (!qColor(q, s.accentColor)) return false; })),
        DEF("visibility", true, 1, visible, KWP(visible, {"visible", true}, {"hidden", false}, {"collapse", false})),
        DEF("pointer-events", true, 1, pointerEvents, KWP(pointerEvents, {"auto", true}, {"none", false})),
        DEF("user-select", true, 1, userSelect, KWP(userSelect, {"auto", true}, {"text", true}, {"all", true}, {"none", false})),
        DEF("border-collapse", true, 1, borderCollapse, KWP(borderCollapse, {"separate", false}, {"collapse", true})),
        {"border-spacing", true, 1, P({ Length a, b; if (!parseLen(q, s, c, a)) return false; b = a; if (!q.end() && !parseLen(q, s, c, b)) return false; s.borderSpacing[0] = a.px; s.borderSpacing[1] = b.px; }),
         [](Style& d, const Style& s) { d.borderSpacing[0] = s.borderSpacing[0]; d.borderSpacing[1] = s.borderSpacing[1]; }, [](const Style& a, const Style& b) { return a.borderSpacing[0] == b.borderSpacing[0] && a.borderSpacing[1] == b.borderSpacing[1]; }, nullptr},
        DEF("text-decoration-line", false, 1, textDecoration, P({ uint8_t d = 0; if (!q.ident("none")) while (!q.end()) { if (q.ident("underline")) d |= 1; else if (q.ident("line-through")) d |= 2; else if (q.ident("overline")) d |= 4; else return false; } s.textDecoration = d; })),
        DEF("vertical-align", false, 1, verticalAlign, KWP(verticalAlign, {"baseline", VAlign::Baseline}, {"top", VAlign::Top}, {"text-top", VAlign::Top}, {"middle", VAlign::Middle}, {"bottom", VAlign::Bottom}, {"text-bottom", VAlign::Bottom}, {"sub", VAlign::Sub}, {"super", VAlign::Super})),
        DEF("text-overflow", false, 1, textEllipsis, KWP(textEllipsis, {"clip", false}, {"ellipsis", true})),
        // --- caja
        DEF("display", false, 1, display, P({ s.flowRoot = q.cur().ident("flow-root"); static const KW<Display> k[] = {{"none", Display::None}, {"contents", Display::Contents}, {"inline", Display::Inline}, {"block", Display::Block}, {"flow-root", Display::Block}, {"inline-block", Display::InlineBlock}, {"flex", Display::Flex}, {"inline-flex", Display::InlineFlex},
            {"grid", Display::Grid}, {"inline-grid", Display::InlineGrid}, {"table", Display::Table}, {"inline-table", Display::InlineTable}, {"table-row", Display::TableRow}, {"table-cell", Display::TableCell}, {"table-row-group", Display::TableRowGroup}, {"table-header-group", Display::TableHeaderGroup},
            {"table-footer-group", Display::TableFooterGroup}, {"table-caption", Display::TableCaption}, {"table-column", Display::TableColumn}, {"table-column-group", Display::TableColumn}, {"list-item", Display::ListItem}}; if (!kw(q, k, s.display)) return false; })),
        DEF("position", false, 1, position, KWP(position, {"static", Position::Static}, {"relative", Position::Relative}, {"absolute", Position::Absolute}, {"fixed", Position::Fixed}, {"sticky", Position::Sticky}, {"-webkit-sticky", Position::Sticky})),
        DEF("box-sizing", false, 1, borderBox, KWP(borderBox, {"content-box", false}, {"border-box", true})),
        DEF("width", false, 1, width, P({ if (!pSize(q, s, c, s.width, false)) return false; })), DEF("height", false, 1, height, P({ if (!pSize(q, s, c, s.height, false)) return false; })),
        DEF("min-width", false, 1, minWidth, P({ if (!pSize(q, s, c, s.minWidth, false)) return false; })), DEF("min-height", false, 1, minHeight, P({ if (!pSize(q, s, c, s.minHeight, false)) return false; })),
        DEF("max-width", false, 1, maxWidth, P({ if (!pSize(q, s, c, s.maxWidth, true)) return false; })), DEF("max-height", false, 1, maxHeight, P({ if (!pSize(q, s, c, s.maxHeight, true)) return false; })),
        SIDE4("margin", margin, if (!pLenAuto(q, s, c, o)) return false;),
        SIDE4("padding", padding, if (!parseLen(q, s, c, o) || (o.kind == Length::Fixed && (o.px < 0 || o.pct < 0))) return false;),
        DEF("top", false, 1, inset[0], P({ if (!pLenAuto(q, s, c, s.inset[0])) return false; })), DEF("right", false, 1, inset[1], P({ if (!pLenAuto(q, s, c, s.inset[1])) return false; })),
        DEF("bottom", false, 1, inset[2], P({ if (!pLenAuto(q, s, c, s.inset[2])) return false; })), DEF("left", false, 1, inset[3], P({ if (!pLenAuto(q, s, c, s.inset[3])) return false; })),
        SIDEB("width", borderWidth, if (!pBorderW(q, s, c, o)) return false;), SIDEB("style", borderStyle, if (!kw(q, kBS, o)) return false;), SIDEB("color", borderColor, if (!qColor(q, o)) return false;),
        DEF("border-top-left-radius", false, 1, radius[0], P({ if (!parseLen(q, s, c, s.radius[0])) return false; })), DEF("border-top-right-radius", false, 1, radius[1], P({ if (!parseLen(q, s, c, s.radius[1])) return false; })),
        DEF("border-bottom-right-radius", false, 1, radius[2], P({ if (!parseLen(q, s, c, s.radius[2])) return false; })), DEF("border-bottom-left-radius", false, 1, radius[3], P({ if (!parseLen(q, s, c, s.radius[3])) return false; })),
        DEF("background-color", false, 1, background, P({ if (!qColor(q, s.background)) return false; })),
        DEF("background-image", false, 1, gradient, P({ std::vector<Gradient> g; std::string raw; if (!q.ident("none")) { Tokens all(q.p, q.e); while (!all.empty() && all.back().is(Tok::WS)) all.pop_back(); if (all.empty()) return false; for (auto& l : splitTop(all, Tok::Comma)) { size_t i = 0; while (i < l.size() && l[i].is(Tok::WS)) i++; if (i == l.size() || !(l[i].is(Tok::Url) || l[i].ident("none") || (l[i].is(Tok::Func) && (l[i].s == "url" || l[i].s.find("gradient") != std::string::npos)))) return false; } raw = tokensToString(all); bool ok = true; do { Gradient k; if (!pGradient(q, k)) { ok = false; break; } g.push_back(k); } while (q.comma()); if (!ok || !q.end()) g.clear(); q.p = q.e; } s.gradient = g; s.bgImage = raw; })),
        DEF("word-break", true, 1, wordBreak, KWP(wordBreak, {"normal", false}, {"keep-all", false}, {"break-all", true}, {"break-word", true})),
        DEF("clip-path", false, 1, clipPath, P({ s.clipPath = q.ident("none") ? std::string() : rest(q); if (!s.clipPath.empty() && s.clipPath.rfind("polygon(", 0) && s.clipPath.rfind("circle(", 0) && s.clipPath.rfind("ellipse(", 0) && s.clipPath.rfind("inset(", 0)) { s.clipPath.clear(); return false; } })),
        DEF("outline-style", false, 1, outlineOn, P({ if (q.ident("none") || q.ident("hidden")) s.outlineOn = false; else if (q.ident("auto") || q.ident("solid") || q.ident("dashed") || q.ident("dotted") || q.ident("double")) s.outlineOn = true; else return false; })),
        DEF("outline-width", false, 1, outlineWidth, P({ Length l; if (q.ident("thin")) s.outlineWidth = 1; else if (q.ident("medium")) s.outlineWidth = 3; else if (q.ident("thick")) s.outlineWidth = 5; else if (parseLen(q, s, c, l)) s.outlineWidth = l.resolve(0); else return false; })),
        DEF("outline-offset", false, 1, outlineOffset, P({ Length l; if (!parseLen(q, s, c, l)) return false; s.outlineOffset = l.resolve(0); })),
        DEF("outline-color", false, 1, outlineColor, P({ if (q.ident("auto") || q.ident("invert") || q.ident("-webkit-focus-ring-color")) s.outlineColor = Color::system(SysColor::Accent); else if (!qColor(q, s.outlineColor)) return false; })),
        DEF("image-rendering", true, 1, pixelated, P({ s.pixelated = q.ident("pixelated") || q.ident("crisp-edges") || q.ident("-webkit-optimize-contrast"); if (!s.pixelated && !q.ident("auto") && !q.ident("smooth")) return false; })),
        DEF("background-size", false, 1, bgSize, P({ s.bgSize = rest(q); })), DEF("background-position", false, 1, bgPos, P({ s.bgPos = rest(q); })), DEF("background-repeat", false, 1, bgRepeat, P({ s.bgRepeat = rest(q); })),
        DEF("text-shadow", true, 1, textShadow, P({ std::vector<Shadow> v2; if (!pShadow(q, s, c, v2)) return false; for (auto& h : v2) if (h.inset || h.spread) return false; s.textShadow = v2; })),
        DEF("text-indent", true, 1, textIndent, P({ Length l; if (!parseLen(q, s, c, l)) return false; s.textIndent = l; })),
        DEF("filter", false, 1, filter, P({ if (!pFilter(q, s, c, s.filter)) return false; })), DEF("backdrop-filter", false, 1, backdropFilter, P({ if (!pFilter(q, s, c, s.backdropFilter)) return false; })),
        DEF("mix-blend-mode", false, 1, blend, KWP(blend, {"normal", MixBlend::Normal}, {"multiply", MixBlend::Multiply}, {"screen", MixBlend::Screen}, {"overlay", MixBlend::Overlay}, {"darken", MixBlend::Darken}, {"lighten", MixBlend::Lighten}, {"color-dodge", MixBlend::ColorDodge}, {"color-burn", MixBlend::ColorBurn}, {"hard-light", MixBlend::HardLight}, {"soft-light", MixBlend::SoftLight}, {"difference", MixBlend::Difference}, {"exclusion", MixBlend::Exclusion}, {"hue", MixBlend::Hue}, {"saturation", MixBlend::Saturation}, {"color", MixBlend::Color}, {"luminosity", MixBlend::Luminosity}, {"plus-lighter", MixBlend::PlusLighter})),
        DEF("isolation", false, 1, isolate, KWP(isolate, {"auto", false}, {"isolate", true})),
        DEF("float", false, 1, floating, KWP(floating, {"none", Float::None}, {"left", Float::Left}, {"right", Float::Right}, {"inline-start", Float::Left}, {"inline-end", Float::Right})),
        DEF("clear", false, 1, clear, KWP(clear, {"none", Clear::None}, {"left", Clear::Left}, {"right", Clear::Right}, {"both", Clear::Both}, {"inline-start", Clear::Left}, {"inline-end", Clear::Right})),
        DEF("container-type", false, 1, containerType, KWP(containerType, {"normal", (uint8_t)0}, {"inline-size", (uint8_t)1}, {"size", (uint8_t)2})),
        DEF("container-name", false, 1, containerName, P({ s.containerName.clear(); if (!q.ident("none")) while (q.cur().is(Tok::Ident)) { s.containerName.push_back(q.cur().s); q.next(); } })),
        DEF("box-shadow", false, 1, shadow, P({ std::vector<Shadow> v2; if (!pShadow(q, s, c, v2)) return false; s.shadow = v2; })),
        DEF("opacity", false, 1, opacity, P({ float n; if (q.cur().is(Tok::Pct)) { n = q.cur().num / 100; q.next(); } else if (!parseNum(q, s, c, n)) return false; s.opacity = std::clamp(n, 0.f, 1.f); })),
        DEF("transform", false, 1, transform, P({ std::vector<TransformOp> o; if (!pTransform(q, s, c, o)) return false; s.transform = o; })),
        {"transform-origin", false, 1, P({ Length o[2] = {Length::percent(.5f), Length::percent(.5f)}; for (int i = 0; i < 2 && !q.end(); i++) { if (q.ident("left")) o[0] = Length::fixed(0); else if (q.ident("right")) o[0] = Length::percent(1); else if (q.ident("top")) o[1] = Length::fixed(0); else if (q.ident("bottom")) o[1] = Length::percent(1); else if (q.ident("center")) {} else if (!parseLen(q, s, c, o[i])) return false; } s.transformOrigin[0] = o[0]; s.transformOrigin[1] = o[1]; }),
         [](Style& d, const Style& s) { d.transformOrigin[0] = s.transformOrigin[0]; d.transformOrigin[1] = s.transformOrigin[1]; }, [](const Style& a, const Style& b) { return a.transformOrigin[0] == b.transformOrigin[0] && a.transformOrigin[1] == b.transformOrigin[1]; }, nullptr},
        DEF("overflow-x", false, 1, overflowX, P({ if (!kw(q, kOv, s.overflowX)) return false; })), DEF("overflow-y", false, 1, overflowY, P({ if (!kw(q, kOv, s.overflowY)) return false; })),
        DEF("z-index", false, 1, zIndex, P({ if (q.ident("auto")) s.zIndex.reset(); else if (q.cur().is(Tok::Num) && !(q.cur().flags & 1)) { s.zIndex = (int)q.cur().num; q.next(); } else return false; })),
        DEF("appearance", false, 1, appearance, KWP(appearance, {"auto", Appearance::Auto}, {"none", Appearance::None}, {"button", Appearance::Auto}, {"textfield", Appearance::Auto}, {"checkbox", Appearance::Auto}, {"radio", Appearance::Auto})),
        DEF("object-fit", false, 1, objectFit, KWP(objectFit, {"fill", ObjectFit::Fill}, {"contain", ObjectFit::Contain}, {"cover", ObjectFit::Cover}, {"none", ObjectFit::None}, {"scale-down", ObjectFit::ScaleDown})),
        DEF("aspect-ratio", false, 1, aspectRatio, P({ if (q.ident("auto")) s.aspectRatio = 0; else { float a, b = 1; if (!parseNum(q, s, c, a)) return false; if (q.slash() && !parseNum(q, s, c, b)) return false; s.aspectRatio = a > 0 && b > 0 ? a / b : 0; } })),
        // --- flex y grid
        DEF("flex-direction", false, 1, flexDirection, KWP(flexDirection, {"row", FlexDir::Row}, {"row-reverse", FlexDir::RowReverse}, {"column", FlexDir::Column}, {"column-reverse", FlexDir::ColumnReverse})),
        DEF("flex-wrap", false, 1, flexWrap, KWP(flexWrap, {"nowrap", FlexWrap::NoWrap}, {"wrap", FlexWrap::Wrap}, {"wrap-reverse", FlexWrap::WrapReverse})),
        DEF("justify-content", false, 1, justifyContent, P({ if (!pAlign(q, s.justifyContent)) return false; })), DEF("align-items", false, 1, alignItems, P({ if (!pAlign(q, s.alignItems)) return false; })),
        DEF("align-content", false, 1, alignContent, P({ if (!pAlign(q, s.alignContent)) return false; })), DEF("align-self", false, 1, alignSelf, P({ if (!pAlign(q, s.alignSelf)) return false; })),
        DEF("justify-items", false, 1, justifyItems, P({ if (!pAlign(q, s.justifyItems)) return false; })), DEF("justify-self", false, 1, justifySelf, P({ if (!pAlign(q, s.justifySelf)) return false; })),
        DEF("flex-grow", false, 1, flexGrow, P({ float n; if (!parseNum(q, s, c, n) || n < 0) return false; s.flexGrow = n; })), DEF("flex-shrink", false, 1, flexShrink, P({ float n; if (!parseNum(q, s, c, n) || n < 0) return false; s.flexShrink = n; })),
        DEF("flex-basis", false, 1, flexBasis, P({ if (q.ident("content")) s.flexBasis = Length::of(Length::MaxContent); else if (!pSize(q, s, c, s.flexBasis, false)) return false; })),
        DEF("order", false, 1, order, P({ if (!q.cur().is(Tok::Num)) return false; s.order = (int)q.cur().num; q.next(); })),
        DEF("row-gap", false, 1, rowGap, P({ if (q.ident("normal")) s.rowGap = Length::fixed(0); else if (!parseLen(q, s, c, s.rowGap)) return false; })), DEF("column-gap", false, 1, columnGap, P({ if (q.ident("normal")) s.columnGap = Length::fixed(0); else if (!parseLen(q, s, c, s.columnGap)) return false; })),
        DEF("grid-template-columns", false, 1, gridColumns, P({ TrackList l; if (!pTracks(q, s, c, l)) return false; s.gridColumns = l; })), DEF("grid-template-rows", false, 1, gridRows, P({ TrackList l; if (!pTracks(q, s, c, l)) return false; s.gridRows = l; })),
        DEF("grid-auto-columns", false, 1, gridAutoColumns, P({ std::vector<TrackSize> l; while (!q.end()) { TrackSize t; if (!pTrack(q, s, c, t)) return false; l.push_back(t); } s.gridAutoColumns = l; })),
        DEF("grid-auto-rows", false, 1, gridAutoRows, P({ std::vector<TrackSize> l; while (!q.end()) { TrackSize t; if (!pTrack(q, s, c, t)) return false; l.push_back(t); } s.gridAutoRows = l; })),
        DEF("grid-template-areas", false, 1, gridAreas, P({ std::vector<std::vector<std::string>> a; if (!q.ident("none")) while (!q.end()) { if (!q.cur().is(Tok::String)) return false; std::vector<std::string> r; std::string w; for (char ch : q.cur().s + " ") { if (ch == ' ' || ch == '\n' || ch == '\t') { if (!w.empty()) r.push_back(w); w.clear(); } else w += ch; } if (r.empty() || (!a.empty() && a[0].size() != r.size())) return false; a.push_back(r); q.next(); } s.gridAreas = a; })),
        {"grid-auto-flow", false, 1, P({ bool col = false; bool dense = false; while (!q.end()) { if (q.ident("row")) col = false; else if (q.ident("column")) col = true; else if (q.ident("dense")) dense = true; else return false; } s.gridFlowColumn = col; s.gridDense = dense; }),
         [](Style& d, const Style& s) { d.gridFlowColumn = s.gridFlowColumn; d.gridDense = s.gridDense; }, [](const Style& a, const Style& b) { return a.gridFlowColumn == b.gridFlowColumn && a.gridDense == b.gridDense; }, nullptr},
        DEF("grid-column-start", false, 1, gridColumnStart, P({ if (!pLine(q, s.gridColumnStart)) return false; })), DEF("grid-column-end", false, 1, gridColumnEnd, P({ if (!pLine(q, s.gridColumnEnd)) return false; })),
        DEF("grid-row-start", false, 1, gridRowStart, P({ if (!pLine(q, s.gridRowStart)) return false; })), DEF("grid-row-end", false, 1, gridRowEnd, P({ if (!pLine(q, s.gridRowEnd)) return false; })),
        {"content", false, 1, P({ s.content.clear(); s.hasContent = false; if (q.ident("none") || q.ident("normal")) return q.end(); s.hasContent = true;
              while (!q.end()) { if (q.cur().is(Tok::String)) { s.content += q.cur().s; q.next(); } else if (q.cur().func("attr")) { Cur a = q.args(); s.content += "\x01" + a.cur().s + "\x01"; } else return false; } }),
         [](Style& d, const Style& s) { d.content = s.content; d.hasContent = s.hasContent; }, [](const Style& a, const Style& b) { return a.content == b.content && a.hasContent == b.hasContent; }, nullptr},
        // --- movimiento
        DEF("transition", false, 1, transition, P({ std::vector<Transition> t; if (!pTransition(q, t)) return false; s.transition = t; })),
        DEF("transition-property", false, 1, transition, SPREAD(transition, prop, true, anyIdent(q, t.prop))), DEF("transition-duration", false, 1, transition, SPREAD(transition, dur, false, pTime(q, t.dur))),
        DEF("transition-delay", false, 1, transition, SPREAD(transition, delay, false, pTime(q, t.delay))), DEF("transition-timing-function", false, 1, transition, SPREAD(transition, ease, false, pEase(q, t.ease))),
        DEF("animation", false, 1, animation, P({ std::vector<Animation> t; if (!pAnimation(q, t)) return false; s.animation = t; })),
        DEF("animation-name", false, 1, animation, SPREAD(animation, name, true, anyIdent(q, t.name))), DEF("animation-duration", false, 1, animation, SPREAD(animation, dur, false, pTime(q, t.dur))),
        DEF("animation-delay", false, 1, animation, SPREAD(animation, delay, false, pTime(q, t.delay))), DEF("animation-timing-function", false, 1, animation, SPREAD(animation, ease, false, pEase(q, t.ease))),
        DEF("animation-iteration-count", false, 1, animation, SPREAD(animation, iter, false, (q.ident("infinite") ? (t.iter = INFINITY, true) : q.cur().is(Tok::Num) ? (t.iter = q.cur().num, q.next(), true) : false))),
        DEF("animation-play-state", false, 1, animation, SPREAD(animation, paused, false, (q.ident("paused") ? (t.paused = true, true) : q.ident("running")))),
    };
    return t;
}
int propId(std::string_view name) {
    static const std::unordered_map<std::string_view, int> m = [] { std::unordered_map<std::string_view, int> r; auto& p = props(); for (size_t i = 0; i < p.size(); i++) r[p[i].name] = (int)i;
        r["word-wrap"] = r["overflow-wrap"]; r["-webkit-backdrop-filter"] = r["backdrop-filter"]; r["-webkit-filter"] = r["filter"]; r["-webkit-appearance"] = r["appearance"]; r["-webkit-user-select"] = r["user-select"]; r["-webkit-box-sizing"] = r["box-sizing"]; r["grid-row-gap"] = r["row-gap"]; r["grid-column-gap"] = r["column-gap"];
        r["margin-block-start"] = r["margin-top"]; r["margin-block-end"] = r["margin-bottom"]; r["margin-inline-start"] = r["margin-left"]; r["margin-inline-end"] = r["margin-right"];
        r["padding-block-start"] = r["padding-top"]; r["padding-block-end"] = r["padding-bottom"]; r["padding-inline-start"] = r["padding-left"]; r["padding-inline-end"] = r["padding-right"]; return r; }();
    auto it = m.find(name); return it == m.end() ? -1 : it->second;
}

// ================================================================ atajos
static const char* kShort[] = {"margin", "padding", "inset", "border", "border-top", "border-right", "border-bottom", "border-left", "border-width", "border-style", "border-color", "border-radius",
    "container", "background", "flex", "flex-flow", "gap", "grid-gap", "overflow", "grid-column", "grid-row", "grid-area", "grid-template", "place-items", "place-content", "place-self", "font", "text-decoration", "list-style",
    "margin-inline", "margin-block", "padding-inline", "padding-block", "all", "outline"};
int shorthandId(std::string_view n) { for (size_t i = 0; i < std::size(kShort); i++) if (n == kShort[i]) return 1000 + (int)i; return -1; }
int shorthandCount() { return (int)std::size(kShort); }
bool isShorthand(std::string_view n) { return shorthandId(n) >= 0; }
const char* propName(int id) { return id >= 1000 ? kShort[id - 1000] : props()[id].name; }

static Tokens one(const char* id) { Token t; t.type = Tok::Ident; t.s = id; return {t}; }
static Tokens num(float v) { Token t; t.type = Tok::Num; t.num = v; return {t}; }
bool expandShorthand(const std::string& n, const Tokens& v, std::vector<std::pair<int, Tokens>>& out) {
    auto put = [&](const std::string& p, const Tokens& t) { out.push_back({propId(p), t}); };
    auto parts = splitTop(v, Tok::WS); if (parts.empty()) return false;
    bool wide = parts.size() == 1 && parts[0].size() == 1 && (parts[0][0].ident("inherit") || parts[0][0].ident("initial") || parts[0][0].ident("unset") || parts[0][0].ident("revert"));
    static const char* S[] = {"top", "right", "bottom", "left"};
    auto four = [&](const std::string& pre, const std::string& suf) { if (parts.size() > 4) return false; for (int i = 0; i < 4; i++) { size_t k = parts.size() == 1 ? 0 : i == 3 ? (parts.size() == 4 ? 3 : 1) : i == 2 ? (parts.size() >= 3 ? 2 : 0) : i; put(pre + S[i] + suf, parts[k]); } return true; };
    auto pair = [&](const char* a, const char* b) { if (parts.size() > 2) return false; put(a, parts[0]); put(b, parts.size() > 1 ? parts[1] : parts[0]); return true; };
    if (n == "margin") return four("margin-", ""); if (n == "padding") return four("padding-", ""); if (n == "inset") return four("", "");
    if (n == "border-width") return four("border-", "-width"); if (n == "border-style") return four("border-", "-style"); if (n == "border-color") return four("border-", "-color");
    if (n == "margin-inline") return pair("margin-left", "margin-right"); if (n == "margin-block") return pair("margin-top", "margin-bottom");
    if (n == "padding-inline") return pair("padding-left", "padding-right"); if (n == "padding-block") return pair("padding-top", "padding-bottom");
    if (n == "container") { size_t k = 0; while (k < v.size() && !v[k].delim('/')) k++; Tokens a(v.begin(), v.begin() + k), b(v.begin() + std::min(v.size(), k + 1), v.end()); auto tr = [](Tokens& t) { while (!t.empty() && t.back().is(Tok::WS)) t.pop_back(); while (!t.empty() && t[0].is(Tok::WS)) t.erase(t.begin()); }; tr(a); tr(b); if (a.empty()) return false; if (b.empty()) b.push_back({Tok::Ident, 0, 0, "normal"}); out.push_back({propId("container-name"), a}); out.push_back({propId("container-type"), b}); return true; }
    if (n == "gap" || n == "grid-gap") return pair("row-gap", "column-gap"); if (n == "overflow") return pair("overflow-x", "overflow-y");
    if (n == "place-items") return pair("align-items", "justify-items"); if (n == "place-content") return pair("align-content", "justify-content"); if (n == "place-self") return pair("align-self", "justify-self");
    if (n == "border" || n.rfind("border-", 0) == 0 && n != "border-radius") {
        Tokens w = one("medium"), st = one("none"), co = one("currentcolor");
        if (wide) w = st = co = parts[0];
        else for (auto& p : parts) {
            size_t u; Color c; BorderStyle b; Cur q(p);
            if (kw(q, kBS, b)) st = p; else if (parseColor(p.data(), p.size(), u, c) && u == p.size()) co = p; else w = p;
        }
        for (int i = 0; i < 4; i++) if (n == "border" || n == std::string("border-") + S[i]) { std::string b = std::string("border-") + S[i]; put(b + "-width", w); put(b + "-style", st); put(b + "-color", co); }
        return true;
    }
    if (n == "border-radius") {
        for (auto& t : v) if (t.delim('/')) { Tokens h; for (auto& k : v) { if (k.delim('/')) break; h.push_back(k); } parts = splitTop(h, Tok::WS); break; }
        if (parts.empty() || parts.size() > 4) return false; static const char* R[] = {"top-left", "top-right", "bottom-right", "bottom-left"};
        for (int i = 0; i < 4; i++) { size_t k = parts.size() == 1 ? 0 : i == 3 ? (parts.size() == 4 ? 3 : 1) : i == 2 ? (parts.size() >= 3 ? 2 : 0) : i; put(std::string("border-") + R[i] + "-radius", parts[k]); }
        return true;
    }
    if (n == "outline") {
        Tokens w = one("medium"), st = one("none"), co = one("currentcolor"); for (auto& p : splitTop(v, Tok::WS)) { size_t u = 0; Color k; if (p[0].ident("none") || p[0].ident("auto") || p[0].ident("solid") || p[0].ident("dashed") || p[0].ident("dotted") || p[0].ident("double") || p[0].ident("hidden")) { st = p; if (p[0].ident("auto")) co = one("auto"); } else if (p[0].is(Tok::Dim) || p[0].is(Tok::Num) || p[0].ident("thin") || p[0].ident("medium") || p[0].ident("thick") || p[0].func("calc")) w = p; else if (p[0].ident("-webkit-focus-ring-color") || parseColor(p.data(), p.size(), u, k) || p[0].func("var")) co = p; else return false; } put("outline-width", w); put("outline-style", st); put("outline-color", co); return true;
    }
    if (n == "background") {
        if (wide) { put("background-color", parts[0]); put("background-image", parts[0]); return true; }
        Tokens col = one("transparent"), img = one("none"); auto layers = splitTop(v, Tok::Comma); Tokens grads, pos, size, rep; bool sl = false;
        for (auto& l : layers) { sl = false; if (&l != &layers[0]) for (auto* t : {&pos, &size, &rep}) if (!t->empty()) { Token cm; cm.type = Tok::Comma; t->push_back(cm); } Tokens l2; for (auto& t : l) { if (t.delim('/')) { l2.push_back({Tok::WS}); l2.push_back(t); l2.push_back({Tok::WS}); } else l2.push_back(t); } auto add = [](Tokens& t, const Tokens& p) { if (!t.empty() && !t.back().is(Tok::Comma)) t.push_back({Tok::WS}); t.insert(t.end(), p.begin(), p.end()); }; for (auto& p : splitTop(l2, Tok::WS)) {
            size_t u; Color c;
            if (parseColor(p.data(), p.size(), u, c) && u == p.size()) col = p;
            else if (p[0].is(Tok::Url) || p[0].func("url") || (p[0].is(Tok::Func) && p[0].s.find("gradient") != std::string::npos)) { if (!grads.empty()) { Token cm; cm.type = Tok::Comma; grads.push_back(cm); } grads.insert(grads.end(), p.begin(), p.end()); }
            else if (p[0].ident("none") || p[0].ident("scroll") || p[0].ident("fixed") || p[0].ident("local") || p[0].ident("border-box") || p[0].ident("padding-box") || p[0].ident("content-box")) {} else if (p[0].delim('/')) sl = true; else if (p[0].ident("repeat") || p[0].ident("no-repeat") || p[0].ident("repeat-x") || p[0].ident("repeat-y") || p[0].ident("space") || p[0].ident("round")) add(rep, p); else if (sl && (p[0].ident("auto") || p[0].ident("cover") || p[0].ident("contain") || p[0].is(Tok::Pct) || p[0].is(Tok::Dim) || p[0].is(Tok::Num) || p[0].is(Tok::Func))) add(size, p); else if (p[0].ident("center") || p[0].ident("left") || p[0].ident("right") || p[0].ident("top") || p[0].ident("bottom") || p[0].is(Tok::Pct) || p[0].is(Tok::Dim) || p[0].is(Tok::Num) || p[0].func("calc")) add(pos, p); else return false;
        } }
        put("background-color", col); put("background-image", grads.empty() ? img : grads); if (!grads.empty()) { put("background-size", size.empty() ? one("auto") : size); put("background-position", pos.empty() ? one("0%") : pos); put("background-repeat", rep.empty() ? one("repeat") : rep); } return true;
    }
    if (n == "flex") {
        if (wide) { for (auto p : {"flex-grow", "flex-shrink", "flex-basis"}) put(p, parts[0]); return true; }
        Tokens g = num(1), sh = num(1), b; Token z; z.type = Tok::Pct; b = {z};
        if (parts.size() == 1 && parts[0][0].ident("none")) { g = num(0); sh = num(0); b = one("auto"); }
        else if (parts.size() == 1 && parts[0][0].ident("auto")) b = one("auto");
        else { int k = 0; for (auto& p : parts) { bool isNum = p.size() == 1 && p[0].is(Tok::Num); if (isNum && k < 2) (k++ ? sh : g) = p; else b = p; } if (parts.size() > 3) return false; }
        put("flex-grow", g); put("flex-shrink", sh); put("flex-basis", b); return true;
    }
    if (n == "flex-flow") { for (auto& p : parts) put(p[0].ident("wrap") || p[0].ident("nowrap") || p[0].ident("wrap-reverse") ? "flex-wrap" : "flex-direction", p); return true; }
    if (n == "grid-column" || n == "grid-row" || n == "grid-area") {
        std::vector<Tokens> l(1); for (auto& t : v) { if (t.delim('/')) l.emplace_back(); else l.back().push_back(t); }
        auto fb = [&](size_t i, size_t j) { if (i < l.size()) return l[i]; Cur q(l[j]); GridLine g; return j < l.size() && pLine(q, g) && g.k == GridLine::Name ? l[j] : one("auto"); };
        if (n == "grid-area") { if (l.size() > 4) return false; put("grid-row-start", l[0]); Tokens c = fb(1, 0); put("grid-column-start", c); put("grid-row-end", fb(2, 0)); put("grid-column-end", l.size() > 3 ? l[3] : l.size() > 1 ? fb(3, 1) : fb(3, 0)); }
        else { if (l.size() > 2) return false; put(n + "-start", l[0]); put(n + "-end", fb(1, 0)); }
        return true;
    }
    if (n == "grid-template") {
        std::vector<Tokens> l(1); int d = 0; bool str = false; for (auto& t : v) { if (t.is(Tok::Func)) d++; if (t.is(Tok::RParen)) d--; if (t.is(Tok::String)) str = true; if (!d && t.delim('/')) l.emplace_back(); else l.back().push_back(t); }
        if (l.size() > 2) return false;
        if (str) { Tokens areas, rows; bool sz = true; for (auto& p : splitTop(l[0], Tok::WS)) { if (p[0].is(Tok::String)) { if (!sz) { auto a = one("auto"); rows.insert(rows.end(), a.begin(), a.end()); } areas.push_back(p[0]); sz = false; } else { rows.insert(rows.end(), p.begin(), p.end()); sz = true; } } if (!sz) rows.push_back(one("auto")[0]); put("grid-template-areas", areas); put("grid-template-rows", rows); }
        else put("grid-template-rows", l[0]);
        put("grid-template-columns", l.size() > 1 ? l[1] : one("none")); return true;
    }
    if (n == "font") {
        if (wide) { for (auto p : {"font-style", "font-weight", "font-size", "line-height", "font-family"}) put(p, parts[0]); return true; }
        put("font-style", one("normal")); put("font-weight", one("normal")); put("line-height", one("normal"));
        size_t i = 0; Tokens rest; Cur q(v);
        while (!q.end()) { const Token& t = q.cur(); if (t.ident("italic") || t.ident("oblique")) put("font-style", {t}); else if (t.ident("bold") || t.ident("bolder") || t.ident("lighter") || (t.is(Tok::Num) && t.num >= 100)) put("font-weight", {t}); else if (t.ident("normal") || t.ident("small-caps")) {} else break; q.next(); i++; }
        if (q.end()) return false; const Token* a = q.p; if (q.cur().is(Tok::Func)) q.args(); else q.next(); const Token* b = q.p; while (b > a && b[-1].is(Tok::WS)) b--; put("font-size", Tokens(a, b));
        if (q.slash()) { put("line-height", {q.cur()}); q.next(); }
        if (q.end()) return false; put("font-family", Tokens(q.p, q.e)); return true;
    }
    if (n == "text-decoration") { Tokens l; for (auto& p : parts) if (p[0].ident("none") || p[0].ident("underline") || p[0].ident("line-through") || p[0].ident("overline") || wide) { if (!l.empty()) l.push_back(Token{Tok::WS}); l.push_back(p[0]); } if (l.empty()) l = one("none"); put("text-decoration-line", l); return true; }
    if (n == "list-style") { for (auto& p : parts) if (!p[0].ident("inside") && !p[0].ident("outside")) put("list-style-type", p); return true; }
    if (n == "all") { if (!wide) return false; for (auto& p : props()) put(p.name, parts[0]); return true; }
    return false;
}

void Style::inheritFrom(const Style& p) {
    static const std::vector<const PropDef*> inh = [] { std::vector<const PropDef*> r; for (auto& d : props()) if (d.inherited) r.push_back(&d); return r; }();
    for (auto* d : inh) d->copy(*this, p);
    custom = p.custom;
}
bool Style::sameInherited(const Style& o) const {
    static const std::vector<const PropDef*> inh = [] { std::vector<const PropDef*> r; for (auto& d : props()) if (d.inherited) r.push_back(&d); return r; }();
    if (custom != o.custom) return false; for (auto* d : inh) if (!d->equal(*this, o)) return false; return true;
}
}  // namespace w2n
