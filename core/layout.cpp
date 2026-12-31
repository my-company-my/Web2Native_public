// Web2Native — algoritmos de layout.
#include "layout.h"
#include <algorithm>
#include <cstring>
#include <climits>
#include <numeric>

namespace w2n {
constexpr float INF = std::numeric_limits<float>::infinity();
static bool out(const Box& b) { return b.placeholderParent != nullptr; }
static bool shrinkKind(const Box& b) { return b.kind == BoxKind::Table || b.kind == BoxKind::Replaced || b.kind == BoxKind::Control; }
static bool intrinsicKw(const Length& l) { return l.kind == Length::MinContent || l.kind == Length::MaxContent || l.kind == Length::FitContent; }

// ================================================================ bordes, tamaños especificados y límites
void Layout::edges(Box& b, float cbW) {
    if (b.kind == BoxKind::Text) return; const Style& s = *b.style; float base = def(cbW) ? cbW : 0; bool nat = b.kind == BoxKind::Control && b.control->native;
    for (int i = 0; i < 4; i++) { b.m[i] = s.margin[i].resolveOr(base, 0); b.b[i] = nat ? 0 : s.border(i); b.p[i] = nat ? 0 : std::max(0.f, s.padding[i].resolveOr(base, 0)); }
    if (b.kind == BoxKind::TableRow || b.kind == BoxKind::TableGroup) for (int i = 0; i < 4; i++) b.m[i] = b.b[i] = b.p[i] = 0;
    if (b.kind == BoxKind::TableCell) for (int i = 0; i < 4; i++) b.m[i] = 0;
}
float Layout::specW(const Box& cb, float cbW) const {
    Box& b = const_cast<Box&>(cb); if (b.kind == BoxKind::Text) return NaN; const Length& l = b.style->width; auto* self = const_cast<Layout*>(this);
    if (intrinsicKw(l)) return l.kind == Length::MinContent ? self->contentIntrinsic(b, false) + b.hb() : l.kind == Length::MaxContent ? self->contentIntrinsic(b, true) + b.hb() : self->fitWidth(b, def(cbW) ? cbW - b.m[1] - b.m[3] : INF, cbW);
    float v = l.resolve(cbW); if (!def(v)) return NaN; return b.style->borderBox ? std::max(v, b.hb()) : std::max(0.f, v) + b.hb();
}
float Layout::specH(const Box& b, float cbH) const {
    if (b.kind == BoxKind::Text) return NaN; float v = b.style->height.resolve(cbH); if (!def(v)) return NaN; return b.style->borderBox ? std::max(v, b.vb()) : std::max(0.f, v) + b.vb();
}
void Layout::minmax(const Box& b, float cbW, float cbH, bool hz, float& mn, float& mx) const {
    const Style& s = *b.style; float ex = s.borderBox ? 0 : hz ? b.hb() : b.vb(), fl = hz ? b.hb() : b.vb(); const Length &a = hz ? s.minWidth : s.minHeight, &z = hz ? s.maxWidth : s.maxHeight; float base = hz ? cbW : cbH;
    auto kw = [&](const Length& l) { if (!hz || !intrinsicKw(l)) return NaN; auto* self = const_cast<Layout*>(this); auto& bb = const_cast<Box&>(b); return l.kind == Length::FitContent ? self->fitWidth(bb, def(cbW) ? cbW : INF, cbW) : self->contentIntrinsic(bb, l.kind == Length::MaxContent) + b.hb(); };
    float v = intrinsicKw(a) ? kw(a) : a.resolve(base) + ex; mn = def(v) ? std::max(v, fl) : fl; v = z.kind == Length::None ? NaN : intrinsicKw(z) ? kw(z) : z.resolve(base) + ex; mx = def(v) ? std::max(v, fl) : INF;
}
float Layout::clampW(const Box& b, float w, float cbW) const { if (b.kind == BoxKind::Text) return w; float mn, mx; minmax(b, cbW, NaN, true, mn, mx); return std::max(mn, std::min(w, mx)); }
float Layout::clampH(const Box& b, float h, float cbH) const { if (b.kind == BoxKind::Text) return h; float mn, mx; minmax(b, NaN, cbH, false, mn, mx); return std::max(mn, std::min(h, mx)); }

struct Key {
    std::string k; Key() { k.reserve(160); } template <class T> Key& n(T v) { k.append((const char*)&v, sizeof v); return *this; } Key& s(const std::string& v) { n((uint32_t)v.size()); k += v; return *this; } Key& s(const std::vector<std::string>& v) { n((uint32_t)v.size()); for (auto& x : v) s(x); return *this; }
};
TextMetrics MeasureCache::text(Backend& be, const TextContent& t, float maxW) {
    Key k; k.n(maxW).n(t.align).n(t.lineHeight).n(t.wrap).n(t.ellipsis).n(t.breakAnywhere).n((uint32_t)t.runs.size()).n(t.indent).n(t.editable).n((uint32_t)t.paras.size()); for (auto& p : t.paras) k.n(p.before).n(p.left).n(p.first).n(p.line).n(p.align); for (auto& a : t.attachments) k.n(a.w).n(a.h).n(a.baseline); for (auto& r : t.runs) k.s(r.text).s(r.family).n(r.size).n(r.weight).n(r.italic).n(r.letterSpacing).n(r.rise).n(r.attachment);
    if (auto i = text_.find(k.k); i != text_.end()) return i->second; if (text_.size() >= 8192) text_.clear(); return text_[std::move(k.k)] = be.measureText(t, maxW);
}
ControlSize MeasureCache::control(Backend& be, const ControlState& c) {
    Key k; k.n(c.kind).s(c.text).s(c.placeholder).s(c.type).n(c.enabled).n(c.checked).n(c.native).n(c.readOnly).n(c.primary).s(c.options).n(c.selected).n(c.indeterminate).n(c.rows).n(c.cols).s(c.family).n(c.fontSize).n(c.weight).n(c.italic).n(c.align).n(c.lineHeight);  // value, min y max no cambian el tamaño
    if (auto i = ctl_.find(k.k); i != ctl_.end()) return i->second; if (ctl_.size() >= 2048) ctl_.clear(); return ctl_[std::move(k.k)] = be.measureControl(c);
}
ControlSize Layout::controlSize(Box& b) { if (!b.ctlOk) { b.ctl = memo.control(be, *b.control); b.ctlOk = true; } return b.ctl; }

// Reemplazados y controles: entrada w/h en NaN = automático. Salida en border box.
void Layout::replacedSize(Box& b, float& w, float& h, float cbW, float cbH) {
    float nw = b.natW, nh = b.natH, ratio = b.style->aspectRatio; bool ctl = b.kind == BoxKind::Control;
    if (ctl) { auto c = controlSize(b); nw = c.w; nh = c.h; } else if (b.viewKind == ViewKind::Canvas || b.viewKind == ViewKind::Video) { ratio = b.natRatio; if (nw <= 0) nw = def(cbW) ? std::max(0.f, cbW - b.hb() - b.m[1] - b.m[3]) : 300; } else if (nw > 0 && nh > 0 && b.viewKind == ViewKind::Image) ratio = nw / nh;
    if (b.kind == BoxKind::NativeTable) { auto t = be.measureTable(*b.table, def(w) ? w - b.hb() : def(cbW) ? cbW : INF); nw = t.w; nh = t.h; ctl = true; ratio = 0; }
    if (!def(w)) w = specW(b, cbW); if (!def(h)) h = specH(b, cbH);
    if (!def(w) && !def(h)) {
        w = nw + b.hb(); h = (ratio > 0 && nw > 0 ? nw / ratio : nh) + b.vb(); float w2 = clampW(b, w, cbW);
        if (ratio > 0 && w2 != w) h = (w2 - b.hb()) / ratio + b.vb(); w = w2; float h2 = clampH(b, h, cbH); if (ratio > 0 && h2 != h) w = clampW(b, (h2 - b.vb()) * ratio + b.hb(), cbW); h = h2;
    } else if (!def(h)) { w = clampW(b, w, cbW); h = clampH(b, (ratio > 0 ? (w - b.hb()) / ratio : nh) + b.vb(), cbH); }
    else if (!def(w)) { h = clampH(b, h, cbH); w = clampW(b, (ratio > 0 ? (h - b.vb()) * ratio : nw) + b.hb(), cbW); }
    else { w = clampW(b, w, cbW); h = clampH(b, h, cbH); }
}

// ================================================================ tamaños intrínsecos
static bool isBfc(const Box& b);
float Layout::contentIntrinsic(Box& b, bool maxc) {
    float& cache = maxc ? b.maxC : b.minC; if (def(cache)) return cache; float r = 0;
    switch (b.kind) {
        case BoxKind::Text: { for (size_t i = 0; i < b.attach.size(); i++) if (Box* k = b.attach[i]) { edges(*k, 0); b.text.attachments[i] = {outerIntrinsic(*k, maxc), 1, 1}; } b.mW = -2; if (!b.sub && !b.text.editable) b.text.indent = b.indent.px; r = memo.text(be, b.full ? *b.full : b.text, maxc || !b.text.wrap ? -1 : 0).w; break; }
        case BoxKind::Replaced: case BoxKind::Control: case BoxKind::NativeTable: { float w = NaN, h = NaN; if (!maxc && (b.style->width.hasPct() || b.style->maxWidth.hasPct())) { r = 0; break; } replacedSize(b, w, h, NaN, NaN); r = w - b.hb(); break; }
        case BoxKind::Flex: {
            bool row = b.style->flexDirection <= FlexDir::RowReverse; float gap = b.style->columnGap.resolveOr(0, 0); int n = 0; float sum = 0, mx = 0;
            for (auto& k : b.kids) if (!out(*k)) { edges(*k, 0); float v = outerIntrinsic(*k, maxc); sum += v; mx = std::max(mx, v); n++; }
            if (float hh = specH(b, NaN); maxc && !row && b.style->flexWrap != FlexWrap::NoWrap && n > 1) { if (!def(hh)) { float a, z; minmax(b, NaN, NaN, false, a, z); if (z < INF) hh = z; } if (def(hh)) { hh -= b.vb(); float rg = b.style->rowGap.resolveOr(hh, 0), y = 0, c = 0; int m = 0, ln = 0; for (auto& k : b.kids) if (!out(*k)) { float w = intrinsic(*k, maxc), mg = k->kind == BoxKind::Text ? 0 : k->m[0] + k->m[2], sh = k->kind == BoxKind::Text ? NaN : specH(*k, NaN); float fb = k->kind == BoxKind::Text || k->style->flexBasis.isAuto() ? NaN : k->style->flexBasis.resolve(NaN); layoutBox(*k, w, def(fb) ? NaN : sh, NaN, NaN); float o = k->h; if (k->kind != BoxKind::Text) { if (def(fb)) o = std::max(fb, def(sh) ? std::min(o, sh) : o); /* la base flexible manda sobre height; el mínimo automático es el contenido, sin pasar de height */ o = clampH(*k, o, NaN); } o += mg; if (m && y + rg + o > hh + .01f) { r += c; ln++; y = c = 0; m = 0; } y += o + (m ? rg : 0); m++; c = std::max(c, outerIntrinsic(*k, maxc)); } r += c + gap * ln; break; } }
            r = row && (maxc || b.style->flexWrap == FlexWrap::NoWrap) ? sum + gap * std::max(0, n - 1) : mx;
            if (!row && maxc && b.style->flexWrap != FlexWrap::NoWrap) {  // columna con varias líneas: el ancho es la suma de los anchos de las líneas
                float lim = specH(b, NaN), mn, mxh; minmax(b, NaN, NaN, false, mn, mxh); if (!def(lim)) lim = b.knownH; if (def(lim)) lim = clampH(b, lim, NaN); else if (mxh < INF) lim = std::max(mn, mxh); if (!def(lim)) break; lim -= b.vb(); float rg = b.style->rowGap.resolveOr(0, 0), used = 0, line = 0; r = 0; bool first = true;
                std::vector<Box*> ks; for (auto& k : b.kids) if (!out(*k)) ks.push_back(k.get()); std::stable_sort(ks.begin(), ks.end(), [](Box* x, Box* y) { return (x->kind == BoxKind::Text ? 0 : x->style->order) < (y->kind == BoxKind::Text ? 0 : y->style->order); });
                for (Box* k : ks) { bool tx = k->kind == BoxKind::Text; float w = intrinsic(*k, true), h = specH(*k, NaN), m = tx ? 0 : k->m[0] + k->m[2], fb = tx ? NaN : k->style->flexBasis.resolve(NaN); layoutBox(*k, w, NaN, NaN, NaN); float body = k->h; if (def(fb)) h = std::max(k->style->borderBox ? std::max(fb, k->vb()) : fb + k->vb(), k->style->minHeight.isAuto() && k->style->overflowY == Overflow::Visible ? std::min(body, def(h) ? h : INF) : 0.f); else if (!def(h)) h = body; h = clampH(*k, h, NaN) + m;
                    float o = w + (tx ? 0 : k->m[1] + k->m[3]); if (!first && used + rg + h > lim + .01f) { r += line + gap; line = used = 0; first = true; } used += h + (first ? 0 : rg); line = std::max(line, o); first = false; }
                r += line; }
            break;
        }
        case BoxKind::Grid: {
            std::vector<GItem> it; std::vector<TrackSize> c, ro; placeGrid(b, it, c, ro, NaN, NaN); for (auto& i : it) { edges(*i.b, 0); i.mn = outerIntrinsic(*i.b, false); i.mx = outerIntrinsic(*i.b, true); i.au = autoMin(*i.b, true, i.mn); }
            std::vector<Track> t(c.size()); for (size_t i = 0; i < c.size(); i++) t[i].size = c[i]; float gap = b.style->columnGap.resolveOr(0, 0); sizeTracks(t, it, true, NaN, gap, maxc ? 2 : 1, false);
            for (auto& x : t) r += x.base; r += gap * std::max(0, (int)t.size() - 1); break;
        }
        case BoxKind::Table: { float mn, h; b.mW = maxc ? -3 : -4; std::vector<float> dummy; mn = 0; h = 0; (void)h; table(b, maxc ? -1 : -2, NaN, mn); r = mn; break; }
        default: { if (b.style->containerType) break; float fl = 0; for (auto& k : b.kids) if (!out(*k)) { edges(*k, 0); float v = outerIntrinsic(*k, maxc); if (maxc && k->style && k->kind != BoxKind::Text && k->style->floating != Float::None) { if (k->style->clear != Clear::None) fl = 0; fl += v; r = std::max(r, fl); } else { if (k->kind != BoxKind::Text && k->style->clear != Clear::None) fl = 0; r = std::max(r, v + (k->kind == BoxKind::Text || isBfc(*k) ? fl : 0)); fl = 0; } } }
    }
    return cache = r;
}
float Layout::intrinsic(Box& b, bool maxc) {
    if (b.kind == BoxKind::Text) return contentIntrinsic(b, maxc); const Length& l = b.style->width; float v;
    if (l.kind == Length::Fixed && l.pct == 0) v = specW(b, NaN); else if (intrinsicKw(l)) v = contentIntrinsic(b, l.kind == Length::MaxContent || (l.kind == Length::FitContent && maxc)) + b.hb();
    else if (b.style->aspectRatio > 0 && !shrinkKind(b) && def(specH(b, NaN))) v = specH(b, NaN) * b.style->aspectRatio;
    else v = contentIntrinsic(b, maxc) + b.hb();
    return clampW(b, v, NaN);
}
float Layout::outerIntrinsic(Box& b, bool maxc) { return std::max(0.f, intrinsic(b, maxc) + (b.kind == BoxKind::Text ? 0 : b.m[1] + b.m[3])); }
// Contribución mínima en una pista con mínimo auto (CSS Grid §6.6).
float Layout::autoMin(Box& b, bool col, float content) {
    if (b.kind == BoxKind::Text) return content; const Style& s = *b.style; const Length &z = col ? s.width : s.height, &m = col ? s.minWidth : s.minHeight; float mg = col ? b.m[1] + b.m[3] : b.m[0] + b.m[2], ex = col ? b.hb() : b.vb();
    if (z.kind == Length::Fixed && !z.hasPct()) return content; if (intrinsicKw(z)) return content; float v = m.resolve(NaN); if (def(v)) return std::max(s.borderBox ? std::max(v, ex) : v + ex, ex) + mg; if (!m.isAuto()) return content;
    return (col ? s.overflowX : s.overflowY) != Overflow::Visible ? ex + mg : content;
}
float Layout::fitWidth(Box& b, float avail, float) { float mx = contentIntrinsic(b, true) + b.hb(); if (mx <= avail) return mx; return std::max(contentIntrinsic(b, false) + b.hb(), avail); }

// ================================================================ caja genérica
static bool isBfc(const Box& b) {
    if (!b.parent || out(b) || b.style->floating != Float::None || b.style->containerType || b.style->flowRoot || (b.kind == BoxKind::Block && b.style->alignContent != Align::Normal) || b.viewKind == ViewKind::Button || b.scrolls()) return true;
    if (b.style->overflowX != Overflow::Visible || b.style->overflowY != Overflow::Visible) return true;
    return b.kind != BoxKind::Block || (b.parent->kind != BoxKind::Block && b.parent->kind != BoxKind::TableCell);
}
// Una caja se mide varias veces con las mismas medidas. Si el resultado ya se conoce no se repite; si la última petición no es la que quedó colocada, settle la coloca al final.
void Layout::layoutBox(Box& b, float w, float h, float cbW, float cbH) {
    const bool flowBox = b.kind == BoxKind::Block || b.kind == BoxKind::TableCell; if (b.kind == BoxKind::Text || b.kind == BoxKind::Replaced || b.kind == BoxKind::Control || b.kind == BoxKind::NativeTable || b.kids.empty()) { realBox(b, w, h, cbW, cbH); return; }
    bool own = !flowBox || isBfc(b); if (!own && fc && !fc->f.empty()) { if (b.memo) b.memo->n = 0; realBox(b, w, h, cbW, cbH); return; }
    Box::Memo k{}; float in[10] = {w, h, cbW, cbH, b.m[0], b.m[2], b.p[0], b.p[1], b.p[2], b.p[3]}; memcpy(k.in, in, sizeof in); k.soft = b.soft; k.own = own; if (!b.memo) b.memo = std::make_unique<Box::Memos>(); auto& M = *b.memo;
    for (int i = 0; i < M.n; i++) { auto& e = M.m[i]; if (e.soft != k.soft || e.own != own || memcmp(e.in, k.in, sizeof k.in) || (!own && i != M.real)) continue; b.w = e.w; b.h = e.h; b.baseline = e.base; b.lastBaseline = e.lbase; b.mTop = e.t; b.mBottom = e.b; b.collapseThrough = e.thr; b.soft = false; if (b.shift) { for (auto& q : b.kids) if (!out(*q)) q->y -= b.shift; b.shift = 0; } M.want = i; b.pending = i != M.real; return; }
    size_t nf = fc ? fc->f.size() : 0; bool ok = realBox(b, w, h, cbW, cbH); if (!own && fc && fc->f.size() > nf) ok = false; if (!ok) { M.n = 0; M.real = M.want = -1; b.pending = false; return; }  // sus floats salen al contenedor
    k.w = b.w; k.h = b.h; k.base = b.baseline; k.lbase = b.lastBaseline; k.t = b.mTop; k.b = b.mBottom; k.thr = b.collapseThrough; int at = M.n < 3 ? M.n++ : (M.at = (M.at + 1) % 3); M.m[at] = k; M.real = M.want = at; b.pending = false;
}
void Layout::settle(Box& b) { if (!b.pending) return; b.pending = false; Box::Memo e = b.memo->m[b.memo->want]; int i = b.memo->want; float x[4] = {b.m[0], b.m[2]}; (void)x; Floats* f = fc; fc = nullptr; b.soft = e.soft; realBox(b, e.in[0], e.in[1], e.in[2], e.in[3]); fc = f; b.memo->real = i; }
bool Layout::realBox(Box& b, float w, float h, float cbW, float cbH) {
    if (b.kind != BoxKind::Text && !b.kids.empty()) b.laid = true;
    b.shift = 0;
    struct Soft { Box& b; ~Soft() { b.soft = false; } } once{b}; b.w = w; b.mTop = {}; b.mBottom = {}; b.collapseThrough = false; b.baseline = b.lastBaseline = NaN;
    if (b.kind != BoxKind::Text) { b.mTop.add(b.m[0]); b.mBottom.add(b.m[2]); }
    if (b.kind == BoxKind::Text) { float oh; text(b, w, oh); b.h = oh; return true; }
    if (b.kind == BoxKind::Replaced || b.kind == BoxKind::Control || b.kind == BoxKind::NativeTable) {
        float ww = w, hh = h; replacedSize(b, ww, hh, cbW, cbH); b.w = w; b.h = hh; if (b.kind == BoxKind::Control) { auto c = controlSize(b); b.baseline = c.baseline > 0 ? b.b[0] + b.p[0] + (b.control->kind == ViewKind::TextArea ? c.baseline : (b.h - b.vb() - c.h) / 2 + c.baseline) : b.h; } else b.baseline = b.h; b.lastBaseline = b.baseline; return true;
    }
    if (!def(h) && b.style->aspectRatio > 0) h = clampH(b, w / b.style->aspectRatio, cbH);
    struct Keep { Layout& l; Floats* f; float x, y; ~Keep() { l.fc = f; l.fox = x; l.foy = y; } } keep{*this, fc, fox, foy}; if (b.kind != BoxKind::Block || isBfc(b)) { fc = nullptr; fox = foy = 0; }
    float cw = std::max(0.f, w - b.hb()), ch = def(h) ? std::max(0.f, h - b.vb()) : NaN, oh = 0;
    bool autoH = !def(h); if (autoH) h = NaN; float forced = h;
    switch (b.kind) {
        case BoxKind::Flex: flex(b, cw, ch, oh); break;
        case BoxKind::Grid: grid(b, cw, ch, oh); break;
        case BoxKind::Table: table(b, cw, ch, oh); break;
        default: { b.h = def(forced) ? forced : NaN; Floats own; bool mine = !fc; if (mine) fc = &own; flow(b, cw, ch, oh); if (mine) { if (autoH) for (auto& f : own.f) oh = std::max(oh, f.y1 - b.b[0] - b.p[0]); fc = nullptr; } }
    }
    if (autoH && b.style->containerType == 2) oh = 0;
    b.h = autoH ? clampH(b, oh + b.vb(), cbH) : forced;
    if (autoH && b.kind == BoxKind::Block && std::fabs(b.h - oh - b.vb()) > .01f) { b.mBottom = {}; b.mBottom.add(b.m[2]); }  // si min-height o max-height cambian la altura, el margen del último hijo no sale de la caja
    if (b.kind == BoxKind::Table && !autoH) b.h = std::max(b.h, oh + b.vb());
    if (Align ac = b.style->alignContent; b.kind == BoxKind::Block && b.viewKind != ViewKind::Button && ac != Align::Normal && b.h > oh + b.vb() + .01f) { float d = b.h - b.vb() - oh; d = ac == Align::End ? d : ac == Align::Center || ac == Align::SpaceAround || ac == Align::SpaceEvenly ? d / 2 : 0; if (d > 0) for (auto& k : b.kids) if (!out(*k)) k->y += d; }  // align-content en un bloque
    if (b.viewKind == ViewKind::Button && b.kind == BoxKind::Block) { float d = (b.h - b.vb() - oh) / 2; if (d > 0) for (auto& k : b.kids) if (!out(*k)) k->y += d; }  // el contenido de un botón va centrado
    if (b.kids.size() == 1 && b.kids[0]->viewKind == ViewKind::Editor) b.kids[0]->h = std::max(b.kids[0]->h, b.h - b.vb());  // tocar en cualquier parte del bloque coloca el cursor
    for (auto& k : b.kids) if (!out(*k) && k->style->floating == Float::None && !def(b.baseline) && def(k->baseline)) b.baseline = k->y + k->baseline;
    if (b.style->overflowY != Overflow::Visible && def(b.baseline)) b.baseline = std::max(0.f, std::min(b.baseline, b.h));  // con scroll, la línea base no sale de la caja
    for (auto it = b.kids.rbegin(); it != b.kids.rend(); ++it) if (!out(**it) && def((*it)->lastBaseline)) { b.lastBaseline = (*it)->y + (*it)->lastBaseline; break; }
    return true;
}

// ================================================================ floats
// Hueco entre los floats a la altura [y0, y1). l y r: lo que ocupan a cada lado. next: siguiente altura donde cambia el hueco.
void Layout::band(float y0, float y1, float X0, float cw, float& l, float& r, float& next) const {
    l = r = 0; next = INF; if (fc) for (auto& f : fc->f) { if (f.y1 <= f.y0 || f.x1 <= f.x0) continue; if (f.y0 < y1 - .01f && f.y1 > y0 + .01f) { if (f.left) l = std::max(l, f.x1 - X0); else r = std::max(r, X0 + cw - f.x0); next = std::min(next, f.y1); } else if (f.y0 >= y1 - .01f) next = std::min(next, f.y0); } l = std::max(0.f, l); r = std::max(0.f, r);
}
float Layout::clearY(Clear c) const { float y = -INF; if (fc && c != Clear::None) for (auto& f : fc->f) if (c == Clear::Both || (c == Clear::Left) == f.left) y = std::max(y, f.y1); return y; }
void Layout::placeFloat(Box& k, float X0, float Y, float cw) {
    float w = k.w + k.m[1] + k.m[3], h = k.h + k.m[0] + k.m[2], y = std::max({Y, fc->top, clearY(k.style->clear)}), l, r, n; for (int i = 0; i < 1000; i++) { band(y, y + std::max(h, .1f), X0, cw, l, r, n); float a, b2, n2; band(y, y + .1f, X0, cw, a, b2, n2); if (l + r <= .01f || w <= cw - l - r + .01f || n == INF) break; float down = INF; for (auto& f : fc->f) if (f.y1 > y + .01f) down = std::min(down, f.y1); if (down == INF) break; y = down; }
    bool left = k.style->floating == Float::Left; float x = left ? X0 + l : X0 + cw - r - w; fc->top = y; fc->f.push_back({x, y, x + w, y + h, left}); k.x = x + k.m[3] - fox; k.y = y + k.m[0] - foy;
}
// Parte un texto en las líneas que caben junto a los floats y el resto. Cada trozo es una vista de texto.
static size_t textLen(const TextContent& t) { size_t n = 0; for (auto& r : t.runs) n += r.text.size(); return n; }
static TextContent textCut(const TextContent& t, size_t from, size_t to) {
    TextContent o = t; o.runs.clear(); o.attachments.clear(); if (from) o.indent = 0; size_t p = 0; for (auto& r : t.runs) { size_t a = std::max(from, p), b = std::min(to, p + r.text.size()); if (a < b) { TextRun k = r; k.text = r.text.substr(a - p, b - a); if (r.attachment >= 0) { k.attachment = (int)o.attachments.size(); o.attachments.push_back(t.attachments[r.attachment]); } o.runs.push_back(std::move(k)); } p += r.text.size(); } return o;
}
void Layout::splitText(Box& b, size_t& i, float cw, float x0, float y0, float y, float& h) {
    Box* k = b.kids[i].get(); layoutTextAttachments(*k, cw); if (k->indent.pct) k->text.indent = k->indent.resolve(cw); TextContent all = k->text; std::vector<Box*> att = k->attach; std::string flat; std::vector<size_t> brk; for (auto& r : all.runs) flat += r.text; size_t N = flat.size();
    for (size_t p = 0; p < N; p++) if (flat[p] == ' ' || flat[p] == '\n' || flat[p] == '\t') brk.push_back(p + 1); else if (p + 2 < N && flat.compare(p, 3, "\xEF\xBF\xBC") == 0) { if (p) brk.push_back(p); brk.push_back(p + 3); p += 2; } if (brk.empty() || brk.back() != N) brk.push_back(N); brk.erase(std::unique(brk.begin(), brk.end()), brk.end());
    size_t at = 0; float Y = y; int sub = 0; Box* cur = k; size_t head = i; float X0 = fox + x0;
    while (at < N) {
        size_t bi = std::upper_bound(brk.begin(), brk.end(), at) - brk.begin(); float l, r, next; TextContent one = textCut(all, at, brk[bi]); TextMetrics m1 = be.measureText(one, -1); float lh = std::max(1.f, m1.h), Ya = foy + y0 + Y; band(Ya, Ya + .5f, X0, cw, l, r, next); { float l2, r2, n2; band(Ya, Ya + lh, X0, cw, l2, r2, n2); if (l2 > l || r2 > r) { l = std::max(l, l2); r = std::max(r, r2); next = std::min(next, n2); } }
        float aw = std::max(0.f, cw - l - r); if (l + r > .01f && cw > .01f && m1.w > aw + .5f) { float dn = INF; for (auto& f : fc->f) if (f.y1 > Ya + .01f) dn = std::min(dn, f.y1); if (dn < INF) { Y += dn - Ya; continue; } }
        size_t end = N; if (next < INF) { int n = std::max(1, (int)std::floor((next - Ya + .01f) / lh)); float lim = n * lh + .6f; auto fits = [&](size_t e) { size_t z = e; while (z > at && flat[z - 1] == ' ') z--; auto m = be.measureText(textCut(all, at, z), aw); return m.h <= lim && (!all.wrap || m.w <= aw + .5f || e == brk[bi]); }; if (!fits(N)) { size_t lo = bi, hi = brk.size() - 1; while (lo < hi) { size_t mid = (lo + hi + 1) / 2; if (fits(brk[mid])) lo = mid; else hi = mid - 1; } end = brk[lo]; } }
        if (sub) { auto nb = std::make_unique<Box>(); nb->kind = BoxKind::Text; nb->node = k->node; nb->part = k->part; nb->style = k->style; nb->viewKind = ViewKind::Text; nb->parent = &b; nb->seq = k->seq; nb->sub = (uint8_t)std::min(127, sub); cur = nb.get(); b.kids.insert(b.kids.begin() + (++i), std::move(nb)); } else k->full = std::make_unique<TextContent>(all);
        size_t z = end; while (z > at && end < N && (flat[z - 1] == ' ' || flat[z - 1] == '\n')) z--; if (z == at) z = end; cur->text = textCut(all, at, z); cur->from = len16(std::string_view(flat).substr(0, at)); cur->attach.clear(); { size_t p = 0; for (auto& rr : all.runs) { if (rr.attachment >= 0 && p >= at && p < z) { Box* a = att[rr.attachment]; cur->attach.push_back(a); if (a && a->parent != cur) { auto& from = a->parent->kids; for (auto q = from.begin(); q != from.end(); ++q) if (q->get() == a) { cur->kids.push_back(std::move(*q)); from.erase(q); break; } a->parent = cur; } } p += rr.text.size(); } }
        cur->mW = -2; layoutBox(*cur, aw, NaN, cw, NaN); cur->x = x0 + l; cur->y = y0 + Y; Y += cur->h; at = end; if (++sub > 126) break;
    }
    h = Y - y; (void)head;
}
// ================================================================ flujo de bloques con colapso de márgenes
static Align justifyOf(const Box& k) { Align a = k.style->justifySelf; return a == Align::Auto && k.parent ? k.parent->style->justifyItems : a; }
static bool justified(const Box& k) { Align a = justifyOf(k); return a == Align::Start || a == Align::End || a == Align::Center; }  // justify-self también alinea bloques
void Layout::flow(Box& b, float cw, float ch, float& outH) {
    if (b.soft && !def(specH(b, NaN))) ch = NaN;
    float pc = b.indefH ? NaN : ch;  // altura para los porcentajes de los hijos
    bool bfc = isBfc(b), topOpen = !bfc && b.b[0] == 0 && b.p[0] == 0, first = true, autoH = !def(ch); float mnH = b.style->minHeight.resolveOr(NaN, 0);
    bool bottomOpen = !bfc && b.b[2] == 0 && b.p[2] == 0 && autoH; float y = 0, x0 = b.b[3] + b.p[3], y0 = b.b[0] + b.p[0]; Box::Strut st;
    auto join = [&](size_t i) { Box& k = *b.kids[i]; if (!k.full) return; k.text = *k.full; k.full.reset(); std::vector<Box*> a = k.attach; size_t j = i + 1; for (; j < b.kids.size() && b.kids[j]->sub; j++) { Box& q = *b.kids[j]; if (q.key) gone.push_back(q.key); a.insert(a.end(), q.attach.begin(), q.attach.end()); for (auto& z : q.kids) { z->parent = &k; k.kids.push_back(std::move(z)); } } k.attach = a; k.mW = -2; b.kids.erase(b.kids.begin() + i + 1, b.kids.begin() + j); };
    for (size_t i = 0; i < b.kids.size(); i++) join(i);  // une los textos que un cálculo anterior partió
    std::vector<Box*> inl;  // floats que aparecen después de parte del texto de su línea
    auto margin = [&] { return first && topOpen ? 0 : st.sum(); };
    auto sizeFloat = [&](Box& k) { edges(k, cw); float w = specW(k, cw), h = specH(k, ch); if (k.kind == BoxKind::Replaced || k.kind == BoxKind::Control || k.kind == BoxKind::NativeTable) replacedSize(k, w, h, cw, ch); else if (!def(w)) w = k.style->aspectRatio > 0 && def(h) ? h * k.style->aspectRatio : fitWidth(k, std::max(0.f, cw - k.m[1] - k.m[3]), cw); w = std::max(clampW(k, w, cw), k.hb()); layoutBox(k, w, def(h) ? clampH(k, h, ch) : h, cw, ch); };
    for (size_t i = 0; i < b.kids.size(); i++) {
        Box& k = *b.kids[i]; float cleared = NaN;
        if (k.kind == BoxKind::Text && !inl.empty()) {  // un float va en la línea donde aparece si cabe, o en la siguiente
            float Y = y + margin(); layoutTextAttachments(k, cw); for (Box* f : inl) {
                std::string flat; for (auto& r : k.text.runs) flat += r.text; size_t off = std::min((size_t)f->anchor, flat.size()); while (off > 0 && flat[off - 1] == ' ') off--; sizeFloat(*f); if (!off) { placeFloat(*f, fox + x0, foy + y0 + Y, cw); continue; } bool any = false; for (auto& q : fc->f) any |= q.y1 > foy + y0 + Y + .01f; float top = 0, bot = 0, used = 0, aw = cw;
                auto end = [&](const TextContent& t, size_t n, float w) { TextContent c = textCut(t, 0, n); c.align = TextAlign::Start; int u = 0; for (auto& r : c.runs) u += len16(r.text); auto m = be.measureText(c, w); auto e = be.measureText(caretAt(c, u), w); float lh = be.measureText(textCut(t, n - 1, n), -1).h; bot = m.h; top = std::max(0.f, m.h - lh); used = e.attachments.empty() ? m.w : e.attachments.back().x; };
                if (!any) end(k.text, off, cw); else { size_t q = i; float h; splitText(b, q, cw, x0, y0, Y, h); size_t p = 0; for (size_t z = i; z <= q; z++) { Box& t = *b.kids[z]; size_t n = textLen(t.text), next = z < q ? at16(flat, b.kids[z + 1]->from) : flat.size(); if (off <= next || z == q) { end(t.text, std::max<size_t>(1, std::min(n, off - p)), t.w); top += t.y - y0 - Y; bot += t.y - y0 - Y; aw = t.w; break; } p = next; } join(i); }
                float w = f->w + f->m[1] + f->m[3]; placeFloat(*f, fox + x0, foy + y0 + Y + (used + w <= aw + .01f ? top : bot), cw);
            } inl.clear();
        }
        if (!out(k) && k.kind != BoxKind::Text && k.style->floating != Float::None) {
            if (k.anchor > 0) { inl.push_back(&k); continue; } sizeFloat(k); placeFloat(k, fox + x0, foy + y0 + y + margin(), cw); continue;
        }
        if (!out(k) && fc && !fc->f.empty()) {
            if (k.kind != BoxKind::Text && k.style->clear != Clear::None) { edges(k, cw); float c = clearY(k.style->clear) - foy - y0, t = y + margin(); Box::Strut s2 = st; s2.add(k.m[0]); float top = y + (first && topOpen ? 0 : s2.sum()); (void)t; if (c > top) { if (first && topOpen) { b.mTop.add(st); } y = c - k.m[0]; st = {}; first = false; topOpen = false; cleared = c; } }
            float l, r, nx, Y = foy + y0 + y + margin(); if (k.kind == BoxKind::Text) { if (first && topOpen) { b.mTop.add(st); st = {}; first = false; } else y += st.sum(), st = {}; first = false; Y = foy + y0 + y; float h; bool any = false; for (auto& f : fc->f) any |= f.y1 > Y + .01f; if (any) { splitText(b, i, cw, x0, y0, y, h); y += h; continue; } }
            else if (isBfc(k) || k.kind != BoxKind::Block) {  // una caja independiente se coloca al lado de los floats, no debajo
                edges(k, cw); Box::Strut s2 = st; s2.add(k.m[0]); float top = first && topOpen ? 0 : s2.sum(); float yy = y + top, w = NaN, H = 1; bool moved = false; for (int t = 0; t < 1000; t++) { band(foy + y0 + yy, foy + y0 + yy + H, fox + x0, cw, l, r, nx); float a = std::max(0.f, cw - l - r); w = specW(k, cw); float hh = specH(k, ch); if (k.kind == BoxKind::Replaced || k.kind == BoxKind::Control || k.kind == BoxKind::NativeTable) replacedSize(k, w, hh, cw, ch); else if (!def(w)) w = k.kind == BoxKind::Table || justified(k) ? fitWidth(k, a - k.m[1] - k.m[3], cw) : a - std::max(0.f, k.m[1] - r) - std::max(0.f, k.m[3] - l); w = std::max(clampW(k, w, cw), k.hb());
                    if (l + r <= .01f && H > 1) break; if (l + r <= .01f || (w <= a + .01f && !(l > .01f && r > .01f && l + r > cw + .01f))) { float h2 = specH(k, ch); layoutBox(k, w, def(h2) ? clampH(k, h2, ch) : h2, cw, ch); if (k.h > H + .01f) { float l2, r2, n2; band(foy + y0 + yy, foy + y0 + yy + k.h, fox + x0, cw, l2, r2, n2); if (l2 > l + .01f || r2 > r + .01f) { H = k.h; continue; } } break; }  // debe caber al lado de los floats en todo su alto
                    float dn = INF; for (auto& f : fc->f) if (f.y1 > foy + y0 + yy + .01f && f.x1 > f.x0) dn = std::min(dn, f.y1); if (dn == INF) break; yy = dn - foy - y0; H = 1; moved = true; }
                if (l + r > .01f || moved) { float hh = specH(k, ch); layoutBox(k, w, def(hh) ? clampH(k, hh, ch) : hh, cw, ch); k.x = x0 + std::max(l, k.m[3]); if (float f = cw - l - r - k.w; f > 0 && k.style->margin[3].isAuto()) k.x = x0 + l + (k.style->margin[1].isAuto() ? f / 2 : f - k.m[1]); if (first && topOpen && !moved) { b.mTop.add(st); b.mTop.add(k.m[0]); yy = y; } k.y = y0 + yy; y = yy + k.h; st = k.mBottom; first = false; continue; }
            }
        }
        if (out(k)) { k.staticX = x0; k.staticY = y0 + y + (first && topOpen ? 0 : st.sum()); continue; }
        edges(k, cw); float w;
        if (k.kind == BoxKind::Text) w = cw;
        else {
            w = specW(k, cw); bool au = !def(w);
            if (au) { if (k.kind == BoxKind::Replaced || k.kind == BoxKind::Control) { float h = specH(k, pc); replacedSize(k, w, h, cw, pc); } else if (k.kind == BoxKind::Table || justified(k)) w = fitWidth(k, cw - k.m[1] - k.m[3], cw); else if (k.style->aspectRatio > 0 && def(specH(k, pc))) w = specH(k, pc) * k.style->aspectRatio; else w = cw - k.m[1] - k.m[3]; }
            w = std::max(clampW(k, w, cw), k.hb());
        }
        float kh = k.kind == BoxKind::Text ? NaN : [&] { float h = specH(k, pc); return def(h) ? clampH(k, h, pc) : h; }(); float ox = fox, oy = foy; size_t nf = fc ? fc->f.size() : 0; float ft = fc ? fc->top : 0; float lead = k.m[3]; if (k.kind != BoxKind::Text && !k.style->margin[3].isAuto() && !k.style->margin[1].isAuto() && justified(k)) lead += std::max(0.f, cw - w - k.m[1] - k.m[3]) * (justifyOf(k) == Align::Center ? .5f : justifyOf(k) == Align::End ? 1 : 0); if (k.kind != BoxKind::Text && k.style->margin[3].isAuto()) if (float f = cw - w - k.m[1]; f > 0) lead = k.style->margin[1].isAuto() ? f / 2 : f; auto shift = [&](float at) { if (fc && k.kind == BoxKind::Block) { fox = ox + x0 + lead; foy = at; } }; Box::Strut s1 = st; s1.add(k.m[0]); float guess = oy + y0 + y + (first && topOpen ? 0 : s1.sum());
        shift(guess); layoutBox(k, w, kh, cw, pc); fox = ox; foy = oy;
        if (fc && k.kind == BoxKind::Block && (nf || fc->f.size() > nf)) { Box::Strut s3 = st; s3.add(k.mTop); float real = oy + y0 + y + (first && topOpen ? 0 : s3.sum()); if (std::fabs(real - guess) > .01f) { fc->f.resize(nf); fc->top = ft; shift(real); layoutBox(k, w, kh, cw, ch); fox = ox; foy = oy; } }
        k.x = x0 + k.m[3];
        if (k.kind != BoxKind::Text) {
            bool l = k.style->margin[3].isAuto(), r = k.style->margin[1].isAuto(); float fr = cw - k.w - k.m[1] - k.m[3];
            if (l && fr > 0) k.x += r ? fr / 2 : fr; else if (!l && !r && justified(k)) k.x += justifyOf(k) == Align::Center ? fr / 2 : justifyOf(k) == Align::End ? fr : 0;
        }
        if (k.collapseThrough && def(cleared)) { y = cleared; k.y = y0 + y; st = {}; continue; }  // con separación de floats, sus márgenes no salen del padre
        if (k.collapseThrough) { st.add(k.mTop); st.add(k.mBottom); k.y = y0 + y + (first && topOpen ? 0 : st.sum()); continue; }
        st.add(k.mTop);
        if (first && topOpen) { b.mTop.add(st); st = {}; } else y += st.sum();
        k.y = y0 + y; y += k.h; st = k.mBottom; first = false;
    }
    for (Box* f : inl) { sizeFloat(*f); placeFloat(*f, fox + x0, foy + y0 + y + margin(), cw); }
    outH = y;
    if (first) {
        if (topOpen) { b.mTop.add(st); if (bottomOpen && mnH <= 0) b.collapseThrough = true; else if (!bfc && b.b[2] == 0 && b.p[2] == 0 && def(ch) && ch == 0 && mnH <= 0) b.collapseThrough = true; }
        else if (bottomOpen) b.mBottom.add(st); else outH = st.sum();
    } else if (bottomOpen) b.mBottom.add(st); else outH = y + (autoH || b.style->alignContent != Align::Normal ? st.sum() : 0);
    outH = std::max(0.f, outH);
}

// ================================================================ texto (inline)
void Layout::layoutTextAttachments(Box& b, float cw) {
    for (size_t i = 0; i < b.attach.size(); i++) {
        Box* k = b.attach[i]; if (!k) continue; edges(*k, cw); float w = specW(*k, cw), h = specH(*k, NaN);
        if (k->kind == BoxKind::Replaced || k->kind == BoxKind::Control || k->kind == BoxKind::NativeTable) replacedSize(*k, w, h, cw, NaN); else if (!def(w)) w = k->style->aspectRatio > 0 && def(h) ? h * k->style->aspectRatio : fitWidth(*k, std::max(0.f, cw - k->m[1] - k->m[3]), cw);
        w = clampW(*k, w, cw); if (def(h)) h = clampH(*k, h, NaN); layoutBox(*k, w, h, cw, NaN);
        bool hid = k->style->overflowX != Overflow::Visible && k->kind != BoxKind::Control; float base = k->viewKind == ViewKind::Button && !def(k->lastBaseline) ? (k->kids.empty() ? k->h - k->b[2] - k->p[2] : k->kids.back()->y + k->kids.back()->h) : hid || !def(k->lastBaseline) ? k->h + k->m[2] : k->style->display == Display::InlineFlex || k->style->display == Display::InlineGrid ? k->baseline : k->lastBaseline;
        TextAttachment a{k->w + k->m[1] + k->m[3], k->h + k->m[0] + k->m[2], base + k->m[0]};
        float fs = b.style->fontSize; if (k->style->verticalAlign == VAlign::Middle) a.baseline = a.h / 2 + fs * .25f; else if (k->style->verticalAlign == VAlign::Top) a.baseline = std::min(a.h, fs * .95f); else if (k->style->verticalAlign == VAlign::Bottom) a.baseline = a.h - fs * .2f;
        b.text.attachments[i] = a;
    }
}
void Layout::text(Box& b, float cw, float& outH) {
    if (b.indent.pct) b.text.indent = b.indent.resolve(cw); else b.text.indent = b.sub ? 0 : b.indent.px;
    if (b.mW != cw || !b.attach.empty()) { b.laid = true; layoutTextAttachments(b, cw); TextContent blank; const TextContent* tc = &b.text; if (b.text.editable && (b.text.runs.empty() || b.text.runs.back().text.empty() || b.text.runs.back().text.back() == '\n')) { blank = b.text; if (!blank.runs.empty()) blank.runs.back().text += "\xC2\xA0"; tc = &blank; }  /* la última línea vacía también ocupa lugar */ b.metrics = memo.text(be, *tc, b.text.wrap || b.text.ellipsis || b.text.align != TextAlign::Start ? cw : -1); if (b.text.editable) b.metrics.h += b.text.tail; b.mW = cw; }
    outH = b.metrics.h; b.baseline = std::round(b.metrics.firstBaseline); b.lastBaseline = b.metrics.lastBaseline + b.baseline - b.metrics.firstBaseline;
    for (size_t i = 0; i < b.attach.size() && i < b.metrics.attachments.size(); i++) if (Box* k = b.attach[i]) { k->x = b.metrics.attachments[i].x + k->m[3]; k->y = b.metrics.attachments[i].y + k->m[0]; }
}

// ================================================================ reparto de espacio (justify-content y align-content)
static void distribute(Align a, float free, int n, float& start, float& between) {
    start = between = 0;
    switch (a) {
        case Align::End: start = free; break; case Align::Center: start = free / 2; break;
        case Align::SpaceBetween: if (free > 0 && n > 1) between = free / (n - 1); break;
        case Align::SpaceAround: if (free > 0) { between = free / n; start = between / 2; } else start = free / 2 * 0; break;
        case Align::SpaceEvenly: if (free > 0) { between = free / (n + 1); start = between; } break; default: break;
    }
}

// ================================================================ flexbox
void Layout::flex(Box& b, float cw, float ch, float& outH) {
    const float forced = ch; if (b.soft && !def(specH(b, NaN))) ch = NaN;  // alto decidido por el contenedor, pero indefinido para los porcentajes
    float pc = b.indefH ? NaN : ch;  // altura para los porcentajes de los hijos
    const Style& s = *b.style; bool row = s.flexDirection <= FlexDir::RowReverse, rev = s.flexDirection == FlexDir::RowReverse || s.flexDirection == FlexDir::ColumnReverse, wrap = s.flexWrap != FlexWrap::NoWrap, wrev = s.flexWrap == FlexWrap::WrapReverse;
    float x0 = b.b[3] + b.p[3], y0 = b.b[0] + b.p[0], mainGap = (row ? s.columnGap : s.rowGap).resolveOr(row ? cw : def(ch) ? ch : 0, 0), crossGap = (row ? s.rowGap : s.columnGap).resolveOr(row ? (def(ch) ? ch : 0) : cw, 0);
    struct It { Box* b; float base = 0, hypo = 0, main = 0, mn = 0, mx = INF, mm = 0, cm = 0, cross = 0; Align al; bool frozen = false; float viol = 0; };
    std::vector<It> items; for (auto& k : b.kids) { if (out(*k)) continue; It i; i.b = k.get(); items.push_back(i); }
    std::stable_sort(items.begin(), items.end(), [](auto& a, auto& c) { return a.b->style->order * (a.b->kind != BoxKind::Text) < c.b->style->order * (c.b->kind != BoxKind::Text); });
    auto alignOf = [&](Box& k) { Align a = k.kind == BoxKind::Text ? Align::Auto : k.style->alignSelf; if (a == Align::Auto) a = s.alignItems; return a == Align::Normal ? Align::Stretch : a; };
    auto crossAuto = [&](Box& k) { return k.kind == BoxKind::Text || (row ? !def(specH(k, pc)) : k.style->width.isAuto() || !def(k.style->width.resolve(cw)) && !intrinsicKw(k.style->width)); };
    auto autoCrossMargin = [&](Box& k) { return k.kind != BoxKind::Text && (row ? k.style->margin[0].isAuto() || k.style->margin[2].isAuto() : k.style->margin[1].isAuto() || k.style->margin[3].isAuto()); };
    auto colWrap = [](Box& k) { return k.kind == BoxKind::Flex && k.style->flexDirection > FlexDir::RowReverse && k.style->flexWrap != FlexWrap::NoWrap; };
    // Ancho de un elemento en un contenedor en columna.
    auto colW = [&](It& i) { Box& k = *i.b; float w = specW(k, cw), av = cw - k.m[1] - k.m[3]; if (!def(w)) { if (k.kind == BoxKind::Replaced || k.kind == BoxKind::Control) { if (i.al == Align::Stretch && !autoCrossMargin(k) && !wrap && k.kind == BoxKind::Control) w = av; else { float h = specH(k, pc); replacedSize(k, w, h, cw, pc); if (i.al == Align::Stretch && !autoCrossMargin(k) && !wrap) w = av; } } else w = i.al == Align::Stretch && !autoCrossMargin(k) && !wrap ? av : fitWidth(k, std::max(0.f, av), cw); } return std::max(clampW(k, w, cw), k.hb()); };
    for (auto& i : items) {
        Box& k = *i.b; k.indefH = !row && !def(pc) && k.kind != BoxKind::Text && !def(specH(k, pc)); edges(k, cw); i.al = alignOf(k); i.mm = row ? k.m[1] + k.m[3] : k.m[0] + k.m[2]; i.cm = row ? k.m[0] + k.m[2] : k.m[1] + k.m[3]; bool tx = k.kind == BoxKind::Text;
        if (row && !wrap && def(ch) && i.al == Align::Stretch && colWrap(k) && !autoCrossMargin(k) && crossAuto(k)) { k.knownH = std::max(0.f, ch - i.cm); k.maxC = NaN; }
        float basis = NaN; const Length& fb = k.style->flexBasis; if (!tx && !fb.isAuto()) { basis = fb.resolve(row ? cw : pc); if (def(basis)) basis = k.style->borderBox ? std::max(basis, row ? k.hb() : k.vb()) : basis + (row ? k.hb() : k.vb()); }
        bool content = !tx && !fb.isAuto() && !def(basis); float sp = tx ? NaN : row ? specW(k, cw) : specH(k, pc); if (!def(basis) && !content) basis = sp;
        if (row) {
            if (!def(basis)) { if ((k.kind == BoxKind::Replaced || k.kind == BoxKind::Control)) { float w = NaN, h = specH(k, pc); replacedSize(k, w, h, cw, pc); basis = w; } else if (!tx && k.style->aspectRatio > 0 && def(specH(k, pc))) basis = specH(k, pc) * k.style->aspectRatio; else basis = contentIntrinsic(k, true) + (tx ? 0 : k.hb()); }
        } else if (!def(basis)) { bool cwr = colWrap(k) && def(sp); layoutBox(k, colW(i), cwr ? sp : NaN, cw, pc); basis = cwr ? k.lineMax + k.vb() : k.h; if (!tx) { float a, z; minmax(k, cw, pc, false, a, z); (void)a; } }
        i.base = basis; i.mn = 0; i.mx = INF; if (!tx) minmax(k, cw, pc, row, i.mn, i.mx);
        // Tamaño mínimo automático: el contenido no se comprime salvo que haya overflow.
        bool ov = !tx && (row ? k.style->overflowX : k.style->overflowY) != Overflow::Visible; if (!ov && (tx || (row ? k.style->minWidth : k.style->minHeight).isAuto())) {
            float c; if (row) c = k.kind == BoxKind::Replaced || k.kind == BoxKind::Control ? (def(sp) ? sp : basis) : contentIntrinsic(k, false) + (tx ? 0 : k.hb()); else { if (k.kind == BoxKind::Text || !def(sp)) { if (def(sp) || !fb.isAuto()) layoutBox(k, colW(i), NaN, cw, pc); c = def(sp) ? sp : k.h; if (!fb.isAuto()) c = k.h; } else { bool cwrap = colWrap(k); layoutBox(k, colW(i), cwrap ? sp : NaN, cw, pc); c = cwrap ? k.lineMax + k.vb() : k.h; } }
            if (def(sp)) c = std::min(c, sp); i.mn = std::max(i.mn, std::min(c, i.mx));
        }
        i.hypo = std::max(i.mn, std::min(i.base, i.mx));
    }
    // Líneas
    float avail = row ? cw : forced, limit = avail; struct Ln { size_t a, z; float cross = 0, y = 0, asc = 0, desc = 0; }; std::vector<Ln> lines; if (!row && !def(avail)) { float mn, mx; minmax(b, cw, NaN, false, mn, mx); if (mx < INF) limit = std::max(mn, mx) - b.vb(); }  // con altura automática, max-height también corta las líneas
    { size_t a = 0; float sum = 0; for (size_t i = 0; i < items.size(); i++) { float o = items[i].hypo + items[i].mm; if (wrap && i > a && def(limit) && sum + mainGap + o > limit + .01f) { lines.push_back({a, i}); a = i; sum = 0; } sum += o + (i > a ? mainGap : 0); } if (items.size() > a) lines.push_back({a, items.size()}); }
    if (!row) { b.lineMax = 0; for (auto& l : lines) { float t = mainGap * (l.z - l.a - 1); for (size_t i = l.a; i < l.z; i++) t += items[i].hypo + items[i].mm; b.lineMax = std::max(b.lineMax, t); } }
    float mainSize = avail;
    if (!def(avail)) { float mx = 0; for (auto& l : lines) { float t = mainGap * (l.z - l.a - 1); for (size_t i = l.a; i < l.z; i++) t += items[i].hypo + items[i].mm; mx = std::max(mx, t); } mainSize = clampH(b, mx + b.vb(), NaN) - b.vb(); }
    // Longitudes flexibles (CSS Flexbox §9.7)
    for (auto& l : lines) {
        float gaps = mainGap * (l.z - l.a - 1), sumH = gaps; for (size_t i = l.a; i < l.z; i++) sumH += items[i].hypo + items[i].mm;
        bool grow = sumH < mainSize; auto fac = [&](It& i) { const Style& k = *i.b->style; return i.b->kind == BoxKind::Text ? (grow ? 0.f : 1.f) : grow ? k.flexGrow : k.flexShrink; };
        for (size_t i = l.a; i < l.z; i++) { auto& t = items[i]; t.frozen = false; t.main = t.base; if (fac(t) == 0 || (grow ? t.base > t.hypo : t.base < t.hypo)) { t.main = t.hypo; t.frozen = true; } }
        auto freeSp = [&] { float f = mainSize - gaps; for (size_t i = l.a; i < l.z; i++) f -= (items[i].frozen ? items[i].main : items[i].base) + items[i].mm; return f; }; float initial = freeSp();
        for (int guard = 0; guard < 1000; guard++) {
            float sf = 0, ss = 0; bool any = false; for (size_t i = l.a; i < l.z; i++) if (!items[i].frozen) { any = true; float f = fac(items[i]); sf += f; float inner = items[i].base - (items[i].b->kind == BoxKind::Text ? 0 : row ? items[i].b->hb() : items[i].b->vb()); ss += f * inner; } if (!any) break;
            float rem = freeSp(); if (sf < 1 && std::fabs(initial * sf) < std::fabs(rem)) rem = initial * sf; float viol = 0;
            for (size_t i = l.a; i < l.z; i++) { auto& t = items[i]; if (t.frozen) continue; float f = fac(t), v = t.base; if (rem != 0) { if (grow) v += rem * f / sf; else { float inner = t.base - (t.b->kind == BoxKind::Text ? 0 : row ? t.b->hb() : t.b->vb()); if (ss > 0) v += rem * (f * inner) / ss; } } float c = std::max(t.mn, std::min(v, t.mx)); t.viol = c - v; viol += t.viol; t.main = c; }
            for (size_t i = l.a; i < l.z; i++) { auto& t = items[i]; if (!t.frozen && (std::fabs(viol) < 1e-4f || (viol > 0 && t.viol > 0) || (viol < 0 && t.viol < 0))) t.frozen = true; }
        }
    }
    // Tamaño transversal
    float crossAvail = row ? forced : cw; const bool soft = !row && !def(ch); bool single = !wrap; float totalCross = 0;
    for (auto& l : lines) {
        float asc = -INF, desc = -INF;
        for (size_t i = l.a; i < l.z; i++) { auto& t = items[i]; Box& k = *t.b;
            if (row) { float h = specH(k, pc); layoutBox(k, t.main, def(h) ? clampH(k, h, pc) : NaN, cw, pc); t.cross = k.h; } else { float w = colW(t); k.soft = soft; layoutBox(k, w, t.main, cw, pc); t.cross = k.w; }
            if (row && t.al == Align::Baseline && !autoCrossMargin(k)) { float bl = (def(k.baseline) ? k.baseline : k.h) + k.m[0]; asc = std::max(asc, bl); desc = std::max(desc, t.cross + t.cm - bl); } else if (!row && t.al == Align::Baseline && !autoCrossMargin(k)) { float bl = k.kind == BoxKind::Text ? 0 : k.m[3]; asc = std::max(asc, bl); desc = std::max(desc, t.cross + t.cm - bl); } else l.cross = std::max(l.cross, t.cross + t.cm); }
        if (asc > -INF) { l.asc = asc; l.desc = desc; l.cross = std::max(l.cross, asc + desc); }
    }
    if (single && !lines.empty()) { if (def(crossAvail)) lines[0].cross = crossAvail; else if (row) lines[0].cross = clampH(b, lines[0].cross + b.vb(), NaN) - b.vb(); }
    for (auto& l : lines) totalCross += l.cross; if (!lines.empty()) totalCross += crossGap * (lines.size() - 1);
    float crossSize = def(crossAvail) ? crossAvail : row ? clampH(b, totalCross + b.vb(), NaN) - b.vb() : totalCross, cs = 0, cb = 0;
    if (!single && !row) for (auto& l : lines) for (size_t i = l.a; i < l.z; i++) { auto& t = items[i]; Box& k = *t.b; if (k.kind == BoxKind::Text || k.kind == BoxKind::Replaced || k.kind == BoxKind::Control || !crossAuto(k) || (t.al == Align::Stretch && !autoCrossMargin(k))) continue; float w = std::max(clampW(k, fitWidth(k, std::max(0.f, l.cross - t.cm), cw), cw), k.hb()); if (w > t.cross + .01f) { k.soft = soft; layoutBox(k, w, t.main, cw, ch); t.cross = k.w; } }
    if (!single) { float fr = crossSize - totalCross; Align ac = s.alignContent; if (ac == Align::Normal || ac == Align::Stretch) { if (fr > 0 && !lines.empty()) for (auto& l : lines) l.cross += fr / lines.size(); } else distribute(ac, fr, (int)lines.size(), cs, cb); if (wrev && fr < 0 && (ac == Align::SpaceAround || ac == Align::SpaceEvenly)) cs = fr; }
    if (!row && wrap) for (auto& l : lines) for (size_t i = l.a; i < l.z; i++) {  // en una columna con varias líneas, el espacio de cada elemento es el ancho de su línea y no el del contenedor
        auto& t = items[i]; Box& k = *t.b; if ((t.al == Align::Stretch && !autoCrossMargin(k)) || !crossAuto(k) || k.kind == BoxKind::Replaced || k.kind == BoxKind::Control) continue; float w = std::max(clampW(k, fitWidth(k, std::max(0.f, l.cross - t.cm), cw), cw), k.hb()); if (std::fabs(w - k.w) > .01f) { layoutBox(k, w, t.main, cw, pc); t.cross = k.w; } }
    float y = cs; for (auto& l : lines) { l.y = y; y += l.cross + crossGap + cb; } if (wrev) for (auto& l : lines) l.y = crossSize - l.y - l.cross;
    // Posición final
    for (auto& l : lines) {
        float used = mainGap * (l.z - l.a - 1); int autos = 0;
        for (size_t i = l.a; i < l.z; i++) { auto& t = items[i]; used += t.main + t.mm; if (t.b->kind != BoxKind::Text) { auto& m = t.b->style->margin; autos += m[row ? 3 : 0].isAuto() + m[row ? 1 : 2].isAuto(); } }
        float fr = mainSize - used, st = 0, bt = 0, am = autos && fr > 0 ? fr / autos : 0; Align jc = s.justifyContent; if (!autos || fr <= 0) distribute(jc == Align::Normal || jc == Align::Stretch ? Align::Start : jc, fr, int(l.z - l.a), st, bt); if (rev && fr < 0 && (jc == Align::SpaceAround || jc == Align::SpaceEvenly)) st = fr; float pos = st;  // con desborde, space-around y space-evenly se alinean al inicio real
        for (size_t i = l.a; i < l.z; i++) {
            auto& t = items[i]; Box& k = *t.b; bool tx = k.kind == BoxKind::Text; auto& mg = k.style->margin; float ms = tx ? 0 : k.m[row ? 3 : 0], me = tx ? 0 : k.m[row ? 1 : 2]; if (!tx && mg[row ? 3 : 0].isAuto()) ms += am; if (!tx && mg[row ? 1 : 2].isAuto()) me += am;
            float mp = pos + ms; pos += ms + t.main + me + mainGap + bt; if (rev) mp = mainSize - mp - t.main;
            float c0 = tx ? 0 : k.m[row ? 0 : 3], c1 = tx ? 0 : k.m[row ? 2 : 1], fc = l.cross - t.cross - c0 - c1, cp = c0;
            bool a0 = !tx && mg[row ? 0 : 3].isAuto(), a1 = !tx && mg[row ? 2 : 1].isAuto(); Align al = t.al; if (wrev) al = al == Align::Start || al == Align::Stretch ? Align::End : al == Align::End ? Align::Start : al;
            if (a0 || a1) { if (fc > 0) cp += a0 && a1 ? fc / 2 : a0 ? fc : 0; }
            else if (t.al == Align::Stretch && crossAuto(k)) {
                if (row) { float h = clampH(k, l.cross - c0 - c1, pc); if (h != k.h || k.kind == BoxKind::Flex || k.kind == BoxKind::Grid || k.kind == BoxKind::Block) { if (tx) {} else layoutBox(k, t.main, h, cw, pc); } t.cross = k.h; } else if (wrap) { float w = clampW(k, l.cross - c0 - c1, cw); k.soft = soft; layoutBox(k, w, t.main, cw, pc); t.cross = k.w; }
                if (wrev) cp += std::max(0.f, l.cross - t.cross - c0 - c1);
            } else if (al == Align::End) cp += fc; else if (al == Align::Center) cp += fc / 2; else if (al == Align::Baseline) cp = (wrev ? l.cross - l.desc : l.asc) - (!row ? 0 : def(k.baseline) ? k.baseline : k.h);
            cp += l.y; k.x = x0 + (row ? mp : cp); k.y = y0 + (row ? cp : mp);
        }
    }
    if (!lines.empty()) { auto& l = lines[0]; Box* p = rev ? items[l.z - 1].b : items[l.a].b; if (row) for (size_t i = l.a; i < l.z; i++) if (items[i].al == Align::Baseline && !autoCrossMargin(*items[i].b)) { p = items[i].b; break; } b.baseline = p->y + (def(p->baseline) ? p->baseline : p->h); }
    outH = row ? (lines.empty() ? 0 : totalCross) : mainSize;
    // Línea base del contenedor: el primer elemento con align-self: baseline de la primera línea o, si no hay, el primero. En orden inverso cuenta desde el otro extremo.
    if (!lines.empty()) { const Ln& l = wrev ? lines.back() : lines[0]; const It* q = nullptr; auto see = [&](const It& t) { bool bl = row && t.al == Align::Baseline && !autoCrossMargin(*t.b); if (!q || (bl && !(row && q->al == Align::Baseline && !autoCrossMargin(*q->b)))) q = &t; }; if (rev) for (size_t i = l.z; i-- > l.a;) see(items[i]); else for (size_t i = l.a; i < l.z; i++) see(items[i]); b.baseline = q->b->y + (def(q->b->baseline) ? q->b->baseline : q->b->h); }
    // Posición estática de los elementos absolutos: como si fueran el único elemento.
    for (auto& k : b.kids) if (out(*k)) { k->staticX = x0; k->staticY = y0; }
}

// ================================================================ grid
void Layout::placeGrid(Box& b, std::vector<GItem>& items, std::vector<TrackSize>& cols, std::vector<TrackSize>& rows, float cw, float ch) {
    const Style& s = *b.style; std::vector<std::pair<std::string, int>> cn = s.gridColumns.names, rn = s.gridRows.names;
    auto expand = [&](const TrackList& l, float avail, float gap, bool horiz, std::vector<TrackSize>& out, std::vector<std::pair<std::string, int>>& nm) {
        out = l.tracks; if (l.autoIndex < 0) return; float fixed = 0, unit = 0; auto sz = [&](const TrackSize& t) { float v = t.max.resolve(avail); if (!def(v) || t.fr > 0) v = t.min.resolve(avail); return def(v) ? std::max(v, 1.f) : 1.f; };
        for (auto& t : l.tracks) fixed += sz(t) + gap; for (auto& t : l.autoTracks) unit += sz(t) + gap; int n = def(avail) ? std::max(1, (int)std::floor((avail + gap - fixed + .01f) / unit)) : 1; if (!def(avail)) { float mn, mx; minmax(b, NaN, NaN, horiz, mn, mx); float ex = horiz ? b.hb() : b.vb(); if (mx < INF) n = std::max(1, (int)std::floor((std::max(mn, mx) - ex + gap - fixed + .01f) / unit)); else if (mn - ex > 0) n = std::max(1, (int)std::ceil((mn - ex + gap - fixed - .01f) / unit)); }  // sin tamaño definido, max-width decide cuántas pistas caben y min-width cuántas hacen falta
        n = std::min(n, 1000);
        for (int i = 0; i < n; i++) out.insert(out.begin() + l.autoIndex + i * l.autoTracks.size(), l.autoTracks.begin(), l.autoTracks.end()); for (auto& x : nm) if (x.second > l.autoIndex + 1) x.second += int(n * l.autoTracks.size()); };
    expand(s.gridColumns, cw, s.columnGap.resolveOr(def(cw) ? cw : 0, 0), true, cols, cn); expand(s.gridRows, ch, s.rowGap.resolveOr(def(ch) ? ch : 0, 0), false, rows, rn);
    int ec = (int)cols.size(), er = (int)rows.size(); if (!s.gridAreas.empty()) { ec = std::max(ec, (int)s.gridAreas[0].size()); er = std::max(er, (int)s.gridAreas.size()); }
    for (int r = 0; r < (int)s.gridAreas.size(); r++) for (int c = 0; c < (int)s.gridAreas[r].size(); c++) { auto& a = s.gridAreas[r][c]; if (a[0] == '.') continue;
        auto ext = [&](std::vector<std::pair<std::string, int>>& v, int p) { bool f = false; for (auto& x : v) { if (x.first == a + "-start") { x.second = std::min(x.second, p + 1); f = true; } if (x.first == a + "-end") x.second = std::max(x.second, p + 2); } if (!f) { v.push_back({a + "-start", p + 1}); v.push_back({a + "-end", p + 2}); } }; ext(cn, c); ext(rn, r); }
    auto line = [&](const GridLine& g, bool end, int n, std::vector<std::pair<std::string, int>>& nm) -> int { if (g.k == GridLine::Line) return g.n > 0 ? g.n - 1 : n + 1 + g.n; if (g.k == GridLine::Name) { for (auto& x : nm) if (x.first == g.name + (end ? "-end" : "-start")) return x.second - 1; for (auto& x : nm) if (x.first == g.name) return x.second - 1; } return INT_MIN; };
    auto res = [&](const GridLine& a, const GridLine& z, int n, std::vector<std::pair<std::string, int>>& nm, int& st, int& sp) {
        int p = line(a, false, n, nm), q = line(z, true, n, nm); sp = 1; st = INT_MIN;
        if (p != INT_MIN && q != INT_MIN) { if (p > q) std::swap(p, q); if (p == q) q = p + 1; st = p; sp = q - p; } else if (p != INT_MIN) { st = p; if (z.k == GridLine::Span) sp = z.n; } else if (q != INT_MIN) { if (a.k == GridLine::Span) sp = a.n; st = q - sp; } else sp = a.k == GridLine::Span ? a.n : z.k == GridLine::Span ? z.n : 1; };
    std::vector<Box*> bs; for (auto& k : b.kids) if (!out(*k)) bs.push_back(k.get()); std::stable_sort(bs.begin(), bs.end(), [](Box* x, Box* y) { return (x->kind == BoxKind::Text ? 0 : x->style->order) < (y->kind == BoxKind::Text ? 0 : y->style->order); });
    int minC = 0, minR = 0;
    for (auto* k : bs) { GItem g{k, INT_MIN, 1, INT_MIN, 1}; if (k->kind != BoxKind::Text) { res(k->style->gridColumnStart, k->style->gridColumnEnd, ec, cn, g.c, g.cs); res(k->style->gridRowStart, k->style->gridRowEnd, er, rn, g.r, g.rs); } if (g.c != INT_MIN) minC = std::min(minC, g.c); if (g.r != INT_MIN) minR = std::min(minR, g.r); items.push_back(g); }
    for (auto& g : items) { if (g.c != INT_MIN) g.c -= minC; if (g.r != INT_MIN) g.r -= minR; } ec -= minC; er -= minR;
    bool cf = s.gridFlowColumn; int nMinor = cf ? std::max(er, 1) : std::max(ec, 1);  // eje fijo del autoflujo
    auto mn = [&](GItem& g) -> int& { return cf ? g.r : g.c; }; auto mns = [&](GItem& g) { return cf ? g.rs : g.cs; }; auto mj = [&](GItem& g) -> int& { return cf ? g.c : g.r; }; auto mjs = [&](GItem& g) { return cf ? g.cs : g.rs; };
    for (auto& g : items) nMinor = std::max(nMinor, (mn(g) == INT_MIN ? 0 : mn(g)) + mns(g));
    std::vector<std::vector<char>> occ; auto need = [&](int n) { while ((int)occ.size() < n) occ.emplace_back(nMinor, 0); }; auto free = [&](int M, int m, int Ms, int ms) { if (m + ms > nMinor) return false; need(M + Ms); for (int i = M; i < M + Ms; i++) for (int j = m; j < m + ms; j++) if (occ[i][j]) return false; return true; }; auto take = [&](GItem& g) { need(mj(g) + mjs(g)); for (int i = mj(g); i < mj(g) + mjs(g); i++) for (int j = mn(g); j < mn(g) + mns(g); j++) occ[i][j] = 1; };
    for (auto& g : items) if (g.c != INT_MIN && g.r != INT_MIN) take(g);
    std::map<int, int> cur; for (auto& g : items) if (mj(g) != INT_MIN && mn(g) == INT_MIN) { int m = s.gridDense ? 0 : cur[mj(g)]; for (;; m++) { if (m + mns(g) > nMinor) { nMinor = m + mns(g); for (auto& r : occ) r.resize(nMinor, 0); } if (free(mj(g), m, mjs(g), mns(g))) break; } mn(g) = m; cur[mj(g)] = m + mns(g); take(g); }
    int M = 0, m = 0; for (auto& g : items) { if (mj(g) != INT_MIN) continue; if (s.gridDense) M = m = 0; if (mn(g) != INT_MIN) { if (!s.gridDense && mn(g) < m) M++; m = mn(g); while (!free(M, m, mjs(g), mns(g))) M++; mj(g) = M; } else { while (!free(M, m, mjs(g), mns(g))) { if (++m + mns(g) > nMinor) { m = 0; M++; } } mj(g) = M; mn(g) = m; } take(g); m = mn(g) + mns(g); if (m >= nMinor) { m = 0; if (!s.gridDense) M = mj(g) + 1; } if (m == 0 && !s.gridDense) M = mj(g) + 1; }
    int nc = ec, nr = er; for (auto& g : items) { nc = std::max(nc, g.c + g.cs); nr = std::max(nr, g.r + g.rs); }
    auto fill = [](std::vector<TrackSize>& v, const std::vector<TrackSize>& au, int before, int n) { TrackSize a; size_t e = v.size(); if (before > 0) { std::vector<TrackSize> p; for (int i = 0; i < before; i++) p.push_back(au.empty() ? a : au[(au.size() - before % au.size() + i) % au.size()]); v.insert(v.begin(), p.begin(), p.end()); e += before; } while ((int)v.size() < n) v.push_back(au.empty() ? a : au[(v.size() - e) % au.size()]); };
    fill(cols, s.gridAutoColumns, -minC, nc); fill(rows, s.gridAutoRows, -minR, nr);
    if (s.gridColumns.autoIndex >= 0 && s.gridColumns.autoFit) for (int c = 0; c < (int)cols.size(); c++) { bool u = false; for (auto& g : items) u |= c >= g.c && c < g.c + g.cs; if (!u) { cols[c] = TrackSize(); cols[c].min = cols[c].max = Length::fixed(0); cols[c].fr = -1; } }  // fr = -1: pista colapsada
}
// mode: 0 normal, 1 min-content, 2 max-content
void Layout::sizeTracks(std::vector<Track>& t, std::vector<GItem>& items, bool col, float avail, float gap, int mode, bool stretch) {
    int n = (int)t.size(); auto at = [&](GItem& g) { return col ? g.c : g.r; }; auto sp = [&](GItem& g) { return col ? g.cs : g.rs; };
    for (auto& k : t) { k.collapsed = k.size.fr < 0; if (k.collapsed) k.size.fr = 0; float a = k.size.min.resolve(avail); k.base = def(a) && !k.size.fitContent ? a : 0; float z = k.size.max.resolve(avail); k.limit = k.size.fr > 0 || !def(z) || k.size.fitContent ? INF : std::max(z, k.base); }
    auto iMin = [&](Track& k) { return k.size.fitContent || !def(k.size.min.resolve(avail)); }; auto iMax = [&](Track& k) { return k.size.fr <= 0 && (k.size.fitContent || !def(k.size.max.resolve(avail))); };
    auto mnOf = [&](Track& k, GItem& g) { return k.size.min.kind == Length::MaxContent ? g.mx : k.size.min.kind == Length::MinContent || k.size.fitContent ? g.mn : g.au; }; auto mxOf = [&](Track& k, GItem& g) { if (k.size.fitContent) { float a = k.size.max.resolve(avail); return std::max(g.mn, def(a) ? std::min(g.mx, a) : g.mx); } return k.size.max.kind == Length::MinContent ? g.mn : g.mx; };
    for (auto& k : t) if (iMax(k)) k.limit = -1;
    auto hasFr = [&](GItem& g) { for (int i = at(g); i < at(g) + sp(g); i++) if (t[i].size.fr > 0) return true; return false; };
    // Elementos de una pista sin fr
    for (auto& g : items) if (sp(g) == 1 && !hasFr(g)) { Track& k = t[at(g)]; if (iMin(k)) k.base = std::max(k.base, mnOf(k, g)); if (iMax(k)) k.limit = std::max(k.limit, mxOf(k, g)); }
    for (auto& k : t) if (k.limit >= 0) k.limit = std::max(k.limit, k.base);
    // Elementos que ocupan varias pistas sin fr, de menor a mayor. Los que ocupan las mismas pistas en número se resuelven juntos.
    std::vector<GItem*> sps; for (auto& g : items) if (sp(g) > 1 && !hasFr(g)) sps.push_back(&g); std::stable_sort(sps.begin(), sps.end(), [&](auto* a, auto* z) { return sp(*a) < sp(*z); });
    for (size_t q0 = 0, q1; q0 < sps.size(); q0 = q1) {
        for (q1 = q0; q1 < sps.size() && sp(*sps[q1]) == sp(*sps[q0]);) q1++; std::vector<float> plan(n, 0);
        auto apply = [&](bool lim) { for (int i = 0; i < n; i++) { if (plan[i] > 0) { if (lim) t[i].limit = (t[i].limit < 0 ? t[i].base : t[i].limit) + plan[i]; else t[i].base += plan[i]; } if (!lim && t[i].limit >= 0) t[i].limit = std::max(t[i].limit, t[i].base); plan[i] = 0; } };
        // Tres pasadas (CSS Grid §12.5): mínimos intrínsecos, mínimos min-content o max-content y mínimos max-content. Cada pista crece hasta su límite; lo que sobra va a las pistas con máximo intrínseco.
        for (int step = 0; step < 3; step++) {
            for (size_t q = q0; q < q1; q++) {
                GItem& g = *sps[q]; int a = at(g), z = a + sp(g); float sum = gap * (z - a - 1); std::vector<int> mi; for (int i = a; i < z; i++) { sum += t[i].base; auto kd = t[i].size.min.kind; if (step == 0 ? iMin(t[i]) : kd == Length::MaxContent || (step == 1 && kd == Length::MinContent)) mi.push_back(i); }
                float ex = (step == 0 ? g.au : step == 1 ? g.mn : g.mx) - sum; std::vector<float> add(n, 0); std::vector<int> open = mi; while (ex > .01f && !open.empty()) { float share = ex / open.size(); std::vector<int> nx; for (int i : open) { float room = t[i].limit >= 0 ? t[i].limit - t[i].base - add[i] : INF, w = std::min(share, std::max(0.f, room)); add[i] += w; ex -= w; if (w >= share - 1e-4f) nx.push_back(i); } if (nx.size() == open.size()) break; open = nx; }
                if (ex > .01f && !mi.empty()) { std::vector<int> b; for (int i : mi) if (step == 2 ? t[i].size.max.kind == Length::MaxContent || (iMax(t[i]) && t[i].size.max.kind != Length::MinContent) : iMax(t[i])) b.push_back(i); if (b.empty()) b = mi; for (int i : b) add[i] += ex / b.size(); } for (int i = a; i < z; i++) plan[i] = std::max(plan[i], add[i]); }
            apply(false);
        }
        std::vector<char> inf(n, 0);
        for (int step = 0; step < 2; step++) {  // máximos intrínsecos y después máximos max-content
            for (size_t q = q0; q < q1; q++) { GItem& g = *sps[q]; int a = at(g), z = a + sp(g); float lim = gap * (z - a - 1); std::vector<int> ma, un; for (int i = a; i < z; i++) { lim += t[i].limit < 0 || t[i].limit == INF ? t[i].base : t[i].limit; if (iMax(t[i]) && (step == 0 || t[i].size.max.kind != Length::MinContent)) { ma.push_back(i); if (t[i].limit < 0 || inf[i]) un.push_back(i); } } float ex = (step ? g.mx : g.mn) - lim; auto& d = un.empty() ? ma : un; if (ex > 0 && !d.empty()) for (int i : d) plan[i] = std::max(plan[i], ex / d.size()); }
            if (!step) for (int i = 0; i < n; i++) inf[i] = plan[i] > 0 && t[i].limit < 0; apply(true);
        }
    }
    // Elementos que ocupan pistas fr: todos a la vez, y solo crecen las pistas fr.
    { std::vector<float> plan(n, 0); for (auto& g : items) { if (!hasFr(g)) continue; int a = at(g), z = a + sp(g); float sum = gap * (z - a - 1), fs = 0; int cnt = 0; bool minc = false; for (int i = a; i < z; i++) { sum += t[i].base; if (t[i].size.fr > 0 && iMin(t[i])) { cnt++; fs += t[i].size.fr; minc |= t[i].size.min.kind == Length::MinContent || t[i].size.min.kind == Length::MaxContent; } } if (!cnt) continue;
          float need = minc ? g.mn : g.au; if (sp(g) > 1 && !minc && g.au == g.mn && g.b->kind != BoxKind::Text) { auto& d = *g.b->style; if (!def((col ? d.width : d.height).resolve(NaN)) && !def((col ? d.minWidth : d.minHeight).resolve(NaN))) need = col ? g.b->hb() + g.b->m[1] + g.b->m[3] : g.b->vb() + g.b->m[0] + g.b->m[2]; }
          float ex = need - sum; if (ex > 0) for (int i = a; i < z; i++) if (t[i].size.fr > 0 && iMin(t[i])) plan[i] = std::max(plan[i], ex * t[i].size.fr / fs); } for (int i = 0; i < n; i++) t[i].base += plan[i]; }
    for (auto& k : t) if (k.limit < 0) k.limit = k.base;
    int vis = 0; for (auto& k : t) vis += !k.collapsed; float gaps = gap * std::max(0, vis - 1); auto freeS = [&] { float f = avail - gaps; for (auto& k : t) f -= k.base; return f; };
    if (mode == 2) { for (auto& k : t) if (k.limit != INF) k.base = k.limit; }
    else if (mode == 0) { float f = def(avail) ? freeS() : INF; if (f == INF) { for (auto& k : t) if (k.limit != INF) k.base = k.limit; } else for (int g = 0; g < n + 1 && f > .01f; g++) { int o = 0; for (auto& k : t) o += k.base < k.limit - 1e-4f && k.size.fr <= 0; if (!o) break; float sh = f / o; for (auto& k : t) if (k.base < k.limit - 1e-4f && k.size.fr <= 0) { float a = std::min(sh, k.limit - k.base); k.base += a; f -= a; } } }
    float tf = 0; for (auto& k : t) tf += k.size.fr;
    if (tf > 0) {
        float fr = 0;
        if (def(avail) && mode == 0) { std::vector<char> inflex(n, 0); for (;;) { float left = avail - gaps, s = 0; for (int i = 0; i < n; i++) { if (t[i].size.fr > 0 && !inflex[i]) s += t[i].size.fr; else left -= t[i].base; } if (s <= 0) { fr = 0; break; } fr = std::max(0.f, left / std::max(s, 1.f)); bool re = false; for (int i = 0; i < n; i++) if (t[i].size.fr > 0 && !inflex[i] && fr * t[i].size.fr < t[i].base - 1e-3f) { inflex[i] = 1; re = true; } if (!re) break; } }
        else if (mode != 1) { for (auto& k : t) if (k.size.fr > 0) fr = std::max(fr, k.base / std::max(1.f, k.size.fr)); for (auto& g : items) { float s = 0, o = gap * (sp(g) - 1); for (int i = at(g); i < at(g) + sp(g); i++) if (t[i].size.fr > 0) s += t[i].size.fr; else o += t[i].base; if (s > 0) fr = std::max(fr, (g.mx - o) / std::max(1.f, s)); } }
        for (auto& k : t) if (k.size.fr > 0) k.base = std::max(k.base, fr * k.size.fr);
    }
    if (stretch && def(avail) && mode == 0) { float f = freeS(); int o = 0; auto au = [&](Track& k) { return !k.collapsed && k.size.fr <= 0 && !k.size.fitContent && !def(k.size.max.resolve(avail)) && k.size.max.kind != Length::MinContent && k.size.max.kind != Length::MaxContent; }; for (auto& k : t) o += au(k); if (f > 0 && o) for (auto& k : t) if (au(k)) k.base += f / o; }
}
void Layout::grid(Box& b, float cw, float ch, float& outH) {
    const Style& s = *b.style; std::vector<GItem> it; std::vector<TrackSize> cs, rs; placeGrid(b, it, cs, rs, cw, ch); float cg = s.columnGap.resolveOr(cw, 0), rg = s.rowGap.resolveOr(def(ch) ? ch : 0, 0), x0 = b.b[3] + b.p[3], y0 = b.b[0] + b.p[0];
    std::vector<Track> C(cs.size()), R(rs.size()); for (size_t i = 0; i < cs.size(); i++) C[i].size = cs[i]; for (size_t i = 0; i < rs.size(); i++) R[i].size = rs[i];
    for (auto& g : it) { edges(*g.b, cw); g.mn = outerIntrinsic(*g.b, false); g.mx = outerIntrinsic(*g.b, true); g.au = autoMin(*g.b, true, g.mn); }
    auto isStretch = [](Align a) { return a == Align::Normal || a == Align::Stretch; }; sizeTracks(C, it, true, cw, cg, 0, isStretch(s.justifyContent));
    auto offs = [&](std::vector<Track>& t, float avail, float gap, Align al, std::vector<float>& o) { float sum = 0; int v = 0; for (auto& k : t) if (!k.collapsed) { sum += k.base; v++; } sum += gap * std::max(0, v - 1); float st = 0, bt = 0; if (def(avail)) distribute(al, avail - sum, std::max(1, v), st, bt); float p = st; o.resize(t.size() + 1); for (size_t i = 0; i < t.size(); i++) { o[i] = p; if (!t[i].collapsed) p += t[i].base + gap + bt; } o[t.size()] = p; return sum; };
    std::vector<float> ox, oy; offs(C, cw, cg, s.justifyContent, ox); auto span = [](std::vector<float>& o, std::vector<Track>& t, int a, int n) { return o[a + n - 1] + t[a + n - 1].base - o[a]; };
    auto just = [&](Box& k) { Align a = k.kind == BoxKind::Text ? Align::Auto : k.style->justifySelf; if (a == Align::Auto) a = s.justifyItems; return a == Align::Normal ? Align::Stretch : a; }; auto algn = [&](Box& k) { Align a = k.kind == BoxKind::Text ? Align::Auto : k.style->alignSelf; if (a == Align::Auto) a = s.alignItems; return a == Align::Normal ? Align::Stretch : a; };
    auto autoM = [](Box& k, int i) { return k.kind != BoxKind::Text && k.style->margin[i].isAuto(); };
    auto widthOf = [&](GItem& g) { Box& k = *g.b; float aw = span(ox, C, g.c, g.cs); edges(k, aw); float av = aw - k.m[1] - k.m[3]; if (k.kind == BoxKind::Text) return aw; float w = specW(k, aw); if (!def(w)) { bool st = just(k) == Align::Stretch && !autoM(k, 1) && !autoM(k, 3); if (k.kind == BoxKind::Replaced || (k.kind == BoxKind::Control && !st)) { float h = specH(k, NaN); replacedSize(k, w, h, aw, NaN); } else w = st && k.style->aspectRatio <= 0 ? av : k.style->aspectRatio > 0 && def(specH(k, NaN)) ? specH(k, NaN) * k.style->aspectRatio : st ? av : fitWidth(k, std::max(0.f, av), aw); } return std::max(clampW(k, w, aw), k.hb()); };
    for (auto& g : it) { float aw = span(ox, C, g.c, g.cs), w = widthOf(g), h = specH(*g.b, NaN); layoutBox(*g.b, w, def(h) ? clampH(*g.b, h, NaN) : NaN, aw, NaN); g.mn = g.mx = g.b->h + (g.b->kind == BoxKind::Text ? 0 : g.b->m[0] + g.b->m[2]); g.au = autoMin(*g.b, false, g.mn); }
    auto R0 = R; sizeTracks(R, it, false, ch, rg, 0, isStretch(s.alignContent)); float av = ch; float sum = offs(R, av, rg, s.alignContent, oy);
    if (!def(ch)) { float c = clampH(b, sum + b.vb(), NaN) - b.vb(); if (c > sum + .01f) { R = R0; av = c; sizeTracks(R, it, false, av, rg, 0, isStretch(s.alignContent)); sum = offs(R, av, rg, s.alignContent, oy); } }
    for (auto& g : it) {
        Box& k = *g.b; float aw = span(ox, C, g.c, g.cs), ah = span(oy, R, g.r, g.rs), w = widthOf(g); bool tx = k.kind == BoxKind::Text; float h = tx ? NaN : specH(k, ah), mt = tx ? 0 : k.m[0], mb = tx ? 0 : k.m[2], ml = tx ? 0 : k.m[3], mr = tx ? 0 : k.m[1];
        if (!def(h) && !tx && algn(k) == Align::Stretch && !autoM(k, 0) && !autoM(k, 2) && k.kind != BoxKind::Replaced && k.style->aspectRatio <= 0) h = ah - mt - mb; if (def(h)) h = clampH(k, h, ah); layoutBox(k, w, h, aw, ah);
        float fx = aw - k.w - ml - mr, fy = ah - k.h - mt - mb, x = ml, y = mt; Align j = just(k), a = algn(k);
        if (autoM(k, 3) || autoM(k, 1)) { if (fx > 0) x += autoM(k, 3) && autoM(k, 1) ? fx / 2 : autoM(k, 3) ? fx : 0; } else if (j == Align::End) x += fx; else if (j == Align::Center) x += fx / 2;
        if (autoM(k, 0) || autoM(k, 2)) { if (fy > 0) y += autoM(k, 0) && autoM(k, 2) ? fy / 2 : autoM(k, 0) ? fy : 0; } else if (a == Align::End) y += fy; else if (a == Align::Center) y += fy / 2;
        k.x = x0 + ox[g.c] + x; k.y = y0 + oy[g.r] + y;
    }
    GItem* p = nullptr; for (auto& g : it) if (!p || g.r < p->r || (g.r == p->r && (algn(*g.b) == Align::Baseline) > (algn(*p->b) == Align::Baseline)) || (g.r == p->r && (algn(*g.b) == Align::Baseline) == (algn(*p->b) == Align::Baseline) && g.c < p->c)) p = &g; if (p) b.baseline = p->b->y + (def(p->b->baseline) ? p->b->baseline : p->b->h);
    outH = sum; for (auto& k : b.kids) if (out(*k)) { k->staticX = x0; k->staticY = y0; }
}

// ================================================================ tabla (layout automático). cw = -1: ancho máximo; -2: ancho mínimo (resultado en outH)
void Layout::table(Box& b, float cw, float ch, float& outH) {
    struct Cell { Box* b; int r, c, rs, cs; float mn, mx, spec, pct; }; std::vector<Box*> rows, groups, caps; std::vector<Cell> cells; bool col = b.style->borderCollapse; float sx = col ? 0 : b.style->borderSpacing[0], sy = col ? 0 : b.style->borderSpacing[1];
    auto addRows = [&](Box& g) { for (auto& r : g.kids) if (r->kind == BoxKind::TableRow) rows.push_back(r.get()); };
    for (int pass = 0; pass < 3; pass++) for (auto& k : b.kids) { if (out(*k)) continue; Display d = k->style->display; int p = d == Display::TableHeaderGroup ? 0 : d == Display::TableFooterGroup ? 2 : 1; if (d == Display::TableCaption) { if (pass == 0) caps.push_back(k.get()); continue; } if (p != pass) continue; if (k->kind == BoxKind::TableGroup) { groups.push_back(k.get()); addRows(*k); } else if (k->kind == BoxKind::TableRow) rows.push_back(k.get()); }
    std::vector<std::vector<char>> occ(rows.size()); int nc = 0;
    for (int r = 0; r < (int)rows.size(); r++) { int c = 0; edges(*rows[r], 0); for (auto& k : rows[r]->kids) { if (out(*k)) continue; while (c < (int)occ[r].size() && occ[r][c]) c++; int rs = std::min(k->rowspan, (int)rows.size() - r), cs = k->colspan; for (int i = r; i < r + rs; i++) { if ((int)occ[i].size() < c + cs) occ[i].resize(c + cs, 0); for (int j = c; j < c + cs; j++) occ[i][j] = 1; } edges(*k, 0);
        if (col) { if (c > 0) k->b[3] = 0; if (r > 0) k->b[0] = 0; }  // bordes colapsados: cada línea se dibuja una sola vez
        float sw = k->style->width.resolve(NaN); if (def(sw) && !k->style->borderBox) sw += k->hb(); cells.push_back({k.get(), r, c, rs, cs, contentIntrinsic(*k, false) + k->hb(), contentIntrinsic(*k, true) + k->hb(), sw, k->style->width.kind == Length::Fixed && k->style->width.pct > 0 ? k->style->width.pct : NaN}); nc = std::max(nc, c + cs); c += cs; } }
    std::vector<float> mn(nc, 0), mx(nc, 0), pct(nc, 0), wd(nc, 0); std::vector<char> fix(nc, 0);
    for (auto& c : cells) if (c.cs == 1) { float m = c.mn, x = std::max(c.mx, m); if (def(c.spec)) { x = std::max(c.spec, m); fix[c.c] = 1; } float sm = c.b->style->minWidth.resolve(NaN); if (def(sm)) { m = std::max(m, sm); x = std::max(x, m); } mn[c.c] = std::max(mn[c.c], m); mx[c.c] = std::max(mx[c.c], x); if (def(c.pct)) pct[c.c] = std::max(pct[c.c], c.pct); }
    for (auto& c : cells) if (c.cs > 1) { float a = sx * (c.cs - 1), z = a; for (int i = c.c; i < c.c + c.cs; i++) { a += mn[i]; z += mx[i]; } float em = c.mn - a, ex = std::max(def(c.spec) ? c.spec : c.mx, c.mn) - z, tot = 0; for (int i = c.c; i < c.c + c.cs; i++) tot += mx[i]; for (int i = c.c; i < c.c + c.cs; i++) { float f = tot > 0 ? mx[i] / tot : 1.f / c.cs; if (em > 0) mn[i] += em * f; if (ex > 0) mx[i] += ex * f; mx[i] = std::max(mx[i], mn[i]); } }
    float sp = nc ? sx * (nc + 1) : 0, smn = 0, smx = 0; for (int i = 0; i < nc; i++) { smn += mn[i]; smx += mx[i]; }
    float capMin = 0; for (auto* k : caps) { edges(*k, 0); capMin = std::max(capMin, outerIntrinsic(*k, false)); }
    if (cw < 0) { outH = std::max(capMin, sp + (cw == -1 ? smx : smn)); return; }
    float W = cw - sp;
    if (W >= smx) { wd = mx; float ex = W - smx, tot = 0; for (int i = 0; i < nc; i++) if (pct[i] > 0) { float t = std::max(mn[i], pct[i] * W); ex -= t - wd[i]; wd[i] = t; } if (ex > 0) { bool au = false; for (int i = 0; i < nc; i++) if (!fix[i] && pct[i] == 0) { au = true; tot += mx[i]; } if (!au) for (int i = 0; i < nc; i++) tot += mx[i]; for (int i = 0; i < nc; i++) if (!au || (!fix[i] && pct[i] == 0)) wd[i] += tot > 0 ? ex * mx[i] / tot : ex / nc; } }
    else if (W > smn && smx > smn) for (int i = 0; i < nc; i++) wd[i] = mn[i] + (mx[i] - mn[i]) * (W - smn) / (smx - smn); else wd = mn;
    std::vector<float> X(nc + 1); X[0] = sx; for (int i = 0; i < nc; i++) X[i + 1] = X[i] + wd[i] + sx;
    std::vector<float> H(rows.size(), 0); for (size_t r = 0; r < rows.size(); r++) { float h = rows[r]->style->height.resolve(NaN); if (def(h)) H[r] = h; }
    std::vector<float> asc(rows.size(), 0), content(cells.size());
    for (size_t i = 0; i < cells.size(); i++) { auto& c = cells[i]; float w = X[c.c + c.cs] - sx - X[c.c]; layoutBox(*c.b, w, NaN, w, NaN); content[i] = c.b->h; float h = specH(*c.b, NaN); if (def(h)) c.b->h = std::max(c.b->h, h); if (c.b->style->verticalAlign == VAlign::Baseline && def(c.b->baseline)) asc[c.r] = std::max(asc[c.r], c.b->baseline); }
    for (size_t i = 0; i < cells.size(); i++) { auto& c = cells[i]; if (c.rs == 1) { float sh = c.b->style->verticalAlign == VAlign::Baseline && def(c.b->baseline) ? asc[c.r] - c.b->baseline : 0; H[c.r] = std::max(H[c.r], c.b->h + sh); } }
    for (auto& c : cells) if (c.rs > 1) { float s = sy * (c.rs - 1); for (int i = c.r; i < c.r + c.rs; i++) s += H[i]; if (c.b->h > s) { float tot = s - sy * (c.rs - 1); for (int i = c.r; i < c.r + c.rs; i++) H[i] += (c.b->h - s) * (tot > 0 ? H[i] / tot : 1.f / c.rs); } }
    float y = 0; for (auto* k : caps) { edges(*k, cw); layoutBox(*k, cw - k->m[1] - k->m[3], NaN, cw, NaN); k->x = b.b[3] + b.p[3] + k->m[3]; k->y = b.b[0] + b.p[0] + y + k->m[0]; y += k->h + k->m[0] + k->m[2]; }
    float th = y + (rows.empty() ? 0 : sy); for (float h : H) th += h + sy; if (def(ch) && ch > th && !rows.empty()) { float tot = std::accumulate(H.begin(), H.end(), 0.f), ex = ch - th; for (auto& h : H) h += tot > 0 ? ex * h / tot : ex / H.size(); th = ch; }
    std::vector<float> Y(rows.size() + 1); Y[0] = y + sy; for (size_t r = 0; r < rows.size(); r++) Y[r + 1] = Y[r] + H[r] + sy; float ox = b.b[3] + b.p[3], oy = b.b[0] + b.p[0];
    for (size_t r = 0; r < rows.size(); r++) { rows[r]->x = ox + sx; rows[r]->y = oy + Y[r]; rows[r]->w = std::max(0.f, cw - 2 * sx); rows[r]->h = H[r]; rows[r]->baseline = asc[r]; }
    for (size_t i = 0; i < cells.size(); i++) { auto& c = cells[i]; float hh = Y[c.r + c.rs] - sy - Y[c.r]; Box& k = *c.b; float free = hh - content[i], sh = 0; VAlign v = k.style->verticalAlign; if (v == VAlign::Middle) sh = free / 2; else if (v == VAlign::Bottom) sh = free; else if (v == VAlign::Baseline && def(k.baseline)) sh = asc[c.r] - k.baseline; sh = std::max(0.f, sh); settle(k); if (sh != k.shift) { for (auto& q : k.kids) if (!out(*q)) q->y += sh - k.shift; k.shift = sh; } if (sh > 0 && def(k.baseline)) k.baseline += sh; k.h = hh; k.x = X[c.c] - sx; k.y = 0; }
    for (auto* g : groups) { float y0 = INF, y1 = 0; edges(*g, 0); for (auto& r : g->kids) if (r->kind == BoxKind::TableRow) { y0 = std::min(y0, r->y); y1 = std::max(y1, r->y + r->h); } if (y0 == INF) y0 = y1 = oy; g->x = ox + sx; g->y = y0; g->w = std::max(0.f, cw - 2 * sx); g->h = y1 - y0; for (auto& r : g->kids) if (r->kind == BoxKind::TableRow) { r->x = 0; r->y -= y0; } }
    outH = th;
}

// ================================================================ posicionamiento
void Layout::layoutAbs(Box& b, Box& cb) {
    const Style& s = *b.style; bool root = !cb.parent; float W = root ? env.width : cb.w - cb.b[1] - cb.b[3], H = root ? std::max(env.height, 0.f) : cb.h - cb.b[0] - cb.b[2]; if (root && s.position == Position::Absolute) H = std::max(H, 0.f);
    edges(b, W); float in[4]; for (int i = 0; i < 4; i++) in[i] = s.inset[i].resolve(i % 2 ? W : H); float bx = root ? 0 : cb.b[3], by = root ? 0 : cb.b[0];
    float sx = b.staticX, sy = b.staticY; for (Box* p = b.placeholderParent; p && p != &cb; p = p->cb ? p->cb : p->parent) { sx += p->x; sy += p->y; } sx -= bx; sy -= by;
    float w = specW(b, W), h = specH(b, H); bool rep = b.kind == BoxKind::Replaced || b.kind == BoxKind::Control;
    if (rep) replacedSize(b, w, h, W, H); else if (!def(w)) { if (def(in[1]) && def(in[3]) && b.kind != BoxKind::Table) w = W - in[1] - in[3] - b.m[1] - b.m[3]; else if (s.aspectRatio > 0 && def(h)) w = h * s.aspectRatio; else w = fitWidth(b, std::max(0.f, W - (def(in[3]) ? in[3] : def(in[1]) ? 0 : sx) - (def(in[1]) ? in[1] : 0) - b.m[1] - b.m[3]), W); }
    w = std::max(clampW(b, w, W), b.hb()); if (!def(h) && def(in[0]) && def(in[2]) && s.height.isAuto()) h = std::max(0.f, H - in[0] - in[2] - b.m[0] - b.m[2]); 
    if (s.height.kind == Length::FitContent) h = NaN; if (def(h)) h = std::max(clampH(b, h, H), b.vb()); layoutBox(b, w, h, W, H);
    if (def(in[3]) && def(in[1])) { float f = W - in[1] - in[3] - b.w; bool l = s.margin[3].isAuto(), r = s.margin[1].isAuto(); b.x = in[3] + (l && r ? std::max(0.f, f / 2) : l ? f - b.m[1] : b.m[3]); } else b.x = def(in[3]) ? in[3] + b.m[3] : def(in[1]) ? W - in[1] - b.m[1] - b.w : sx + b.m[3];
    if (def(in[0]) && def(in[2])) { float f = H - in[0] - in[2] - b.h; bool t = s.margin[0].isAuto(), d = s.margin[2].isAuto(); b.y = in[0] + (t && d ? f / 2 : t ? f - b.m[2] : b.m[0]); } else b.y = def(in[0]) ? in[0] + b.m[0] : def(in[2]) ? H - in[2] - b.m[2] - b.h : sy + b.m[0];
    b.x += bx; b.y += by;
}
void Layout::place(Box& b, Box& root) {
    settle(b); if (b.laid) for (auto& kp : b.kids) { Box& k = *kp; k.stx = k.sty = 0; if (out(k)) continue; if (k.kind != BoxKind::Text && k.style->position == Position::Relative) { auto& s = *k.style; float l = s.inset[3].resolve(b.w - b.hb()), r = s.inset[1].resolve(b.w - b.hb()), t = s.inset[0].resolve(b.h - b.vb()), d = s.inset[2].resolve(b.h - b.vb()); k.x += def(l) ? l : def(r) ? -r : 0; k.y += def(t) ? t : def(d) ? -d : 0; } }
    for (auto& kp : b.kids) { Box& k = *kp; if (out(k)) { Box* cb = &root; if (k.part == 253) cb = k.placeholderParent;  // marcador de lista: siempre respecto a su <li>
        else if (k.style->position != Position::Fixed) for (Box* p = k.placeholderParent; p; p = p->parent) if (p->kind != BoxKind::Text && (p->style->position != Position::Static || !p->style->transform.empty())) { cb = p; break; } k.cb = cb; k.parent = cb; layoutAbs(k, *cb); cb->abs.push_back(&k); } place(k, root); }
}
void Layout::extents(Box& b) {
    float r = 0, d = 0; auto inc = [&](Box& k) { float m1 = k.kind == BoxKind::Text ? 0 : std::max(0.f, k.m[1]), m2 = k.kind == BoxKind::Text ? 0 : std::max(0.f, k.m[2]); bool vis = k.kind != BoxKind::Text && k.style->overflowX == Overflow::Visible; float kw = k.kind == BoxKind::Text ? (k.text.wrap ? 0 : k.metrics.w) : k.w; r = std::max(r, k.x + std::max(kw, vis ? k.scrollW : 0) + m1); d = std::max(d, k.y + std::max(k.h, vis ? k.scrollH : 0) + m2); };
    bool d0 = b.laid || !b.synced || b.viewKind == ViewKind::Canvas || b.viewKind == ViewKind::Video || !(b.last == Rect{b.x, b.y, b.w, b.h}); for (int i = 0; i < 4; i++) d0 |= b.lastIn[i] != b.b[i] + b.p[i];
    for (auto& k : b.kids) { extents(*k); d0 |= k->dirty; } for (auto* k : b.abs) d0 |= k->dirty; b.dirty = d0; if (!d0) return; for (auto& k : b.kids) if (!out(*k)) inc(*k); if (b.kind != BoxKind::Text && !b.kids.empty()) { d += b.p[2] + b.b[2]; r += b.p[1] + b.b[1]; } float r0 = r, d1 = d; r = d = 0; for (auto* k : b.abs) if (k->style->position != Position::Fixed) inc(*k); bool cl = b.kind != BoxKind::Text && (b.style->overflowX != Overflow::Visible || b.style->overflowY != Overflow::Visible); if (cl && r > 0) r += b.b[1]; if (cl && d > 0) d += b.b[2]; b.scrollW = std::max(r0, r); b.scrollH = std::max(d1, d);
}
void Layout::run(Box& root) {
    edges(root, env.width); float w = specW(root, env.width), h = specH(root, env.height); if (!def(w)) w = env.width - root.m[1] - root.m[3]; layoutBox(root, clampW(root, w, env.width), def(h) ? clampH(root, h, env.height) : NaN, env.width, env.height); root.x = root.m[3]; root.y = root.m[0];
    place(root, root); extents(root);
}

void transformMatrix(const Style& s, float w, float h, float m[6]) {
    float r[6] = {1, 0, 0, 1, 0, 0}; auto mul = [&](const float b[6]) { float a[6]; std::copy(r, r + 6, a); r[0] = a[0] * b[0] + a[2] * b[1]; r[1] = a[1] * b[0] + a[3] * b[1]; r[2] = a[0] * b[2] + a[2] * b[3]; r[3] = a[1] * b[2] + a[3] * b[3]; r[4] = a[0] * b[4] + a[2] * b[5] + a[4]; r[5] = a[1] * b[4] + a[3] * b[5] + a[5]; };
    float ox = s.transformOrigin[0].resolveOr(w, w / 2) - w / 2, oy = s.transformOrigin[1].resolveOr(h, h / 2) - h / 2; float o1[6] = {1, 0, 0, 1, ox, oy}, o2[6] = {1, 0, 0, 1, -ox, -oy}; mul(o1);
    for (auto& t : s.transform) { float k[6] = {1, 0, 0, 1, 0, 0}, d = 0.01745329252f; switch (t.k) { case TransformOp::Translate: k[4] = t.x.resolveOr(w, 0); k[5] = t.y.resolveOr(h, 0); break; case TransformOp::Scale: k[0] = t.a; k[3] = t.b; break; case TransformOp::Rotate: k[0] = k[3] = std::cos(t.a * d); k[1] = std::sin(t.a * d); k[2] = -k[1]; break; case TransformOp::SkewX: k[2] = std::tan(t.a * d); break; case TransformOp::SkewY: k[1] = std::tan(t.a * d); break; case TransformOp::Matrix: std::copy(t.m, t.m + 6, k); } mul(k); }
    mul(o2); std::copy(r, r + 6, m);
}
}  // namespace w2n
