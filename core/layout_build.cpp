// Web2Native — construcción del árbol de cajas a partir del DOM con estilos.
#include "layout.h"
#include <algorithm>
#include <cstring>

namespace w2n {
static bool isInlineLevel(Display d) { return d == Display::Inline || d == Display::InlineBlock || d == Display::InlineFlex || d == Display::InlineGrid || d == Display::InlineTable; }
static bool isReplacedTag(const std::string& t) { return t == "img" || t == "canvas" || t == "video" || t == "audio" || t == "svg" || t == "iframe" || t == "object"; }
static bool isControlTag(const std::string& t) { return t == "button" || t == "input" || t == "select" || t == "textarea" || t == "progress" || t == "meter"; }

struct Layout::InlineCtx {
    std::unique_ptr<Box> box; bool lastSpace = true; int count = 3; std::vector<std::unique_ptr<Box>> pending;  // absolutos que van después del texto en curso
};
std::unique_ptr<Box> Layout::makeBox(Node* n, std::shared_ptr<const Style> s, uint8_t part) {
    auto b = std::make_unique<Box>(); b->node = n; b->part = part; b->style = s;
    switch (s->display) {
        case Display::Flex: case Display::InlineFlex: b->kind = BoxKind::Flex; break;
        case Display::Grid: case Display::InlineGrid: b->kind = BoxKind::Grid; break;
        case Display::Table: case Display::InlineTable: b->kind = BoxKind::Table; break;
        case Display::TableRow: b->kind = BoxKind::TableRow; break;
        case Display::TableCell: b->kind = BoxKind::TableCell; break;
        case Display::TableRowGroup: case Display::TableHeaderGroup: case Display::TableFooterGroup: b->kind = BoxKind::TableGroup; break;
        default: break;
    }
    if (b->scrolls()) b->viewKind = ViewKind::Scroll;
    return b;
}
static void applyTransform(std::string& s, TextTransform t) {
    if (t == TextTransform::None) return; bool start = true;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = s[i], n = i + 1 < s.size() ? s[i + 1] : 0;
        bool up = t == TextTransform::Upper || (t == TextTransform::Capitalize && start), lo = t == TextTransform::Lower;
        if (c < 128) { start = !(isalnum(c) || c == '\''); if (up && c >= 'a' && c <= 'z') s[i] -= 32; else if (lo && c >= 'A' && c <= 'Z') s[i] += 32; }
        else if (c == 0xC3) { start = false; if (up && n >= 0xA0 && n != 0xB7 && n != 0xBF) s[i + 1] -= 32; else if (lo && n >= 0x80 && n <= 0x9E && n != 0x97) s[i + 1] += 32; i++; }  // á, é, ñ, ü…
        else start = false;
    }
}
static TextRun runFor(const Style& s, uint32_t node, uint8_t deco, Color bg) {
    TextRun r; r.family = s.fontFamily; r.size = s.fontSize; r.weight = s.fontWeight; r.italic = s.italic; r.color = s.color; r.background = bg; r.deco = deco | s.textDecoration;
    r.letterSpacing = s.letterSpacing; r.node = node; r.cursor = s.cursor; if (s.verticalAlign == VAlign::Super) r.rise = s.fontSize * .45f; else if (s.verticalAlign == VAlign::Sub) r.rise = -s.fontSize * .2f; r.shadow = s.textShadow; for (auto& h : r.shadow) if (h.color.kind == Color::Current) h.color = s.color; return r;
}
static bool sameLook(const TextRun& a, const TextRun& b) { return a.attachment < 0 && b.attachment < 0 && a.node == b.node && a.family == b.family && a.size == b.size && a.weight == b.weight && a.italic == b.italic && a.color == b.color && a.background == b.background && a.deco == b.deco && a.letterSpacing == b.letterSpacing && a.rise == b.rise && a.shadow == b.shadow; }

void Layout::flush(Box& box, InlineCtx& ic) {
    if (!ic.box) return; auto t = std::move(ic.box); ic.lastSpace = true; auto& r = t->text.runs;
    // El espacio final de la línea no cuenta.
    WhiteSpace ws = box.style->whiteSpace;
    if (ws == WhiteSpace::Normal || ws == WhiteSpace::NoWrap || ws == WhiteSpace::PreLine)
        while (!r.empty() && r.back().attachment < 0) { auto& s = r.back().text; while (!s.empty() && s.back() == ' ') s.pop_back(); if (!s.empty()) break; r.pop_back(); }
    if (!r.empty() && r.back().attachment < 0 && !r.back().text.empty() && r.back().text.back() == '\n') { r.back().text.pop_back(); if (r.back().text.empty() && r.size() > 1) r.pop_back(); }
    if ((box.kind == BoxKind::Flex || box.kind == BoxKind::Grid) && std::all_of(r.begin(), r.end(), [](const TextRun& q) { return q.attachment < 0 && q.text.find_first_not_of(" \n") == std::string::npos; })) r.clear();  // un elemento anónimo con solo espacios no existe
    if (!r.empty()) { t->parent = &box; box.kids.push_back(std::move(t)); }
    for (auto& p : ic.pending) box.kids.push_back(std::move(p)); ic.pending.clear();
}
static Box& inlineBox(Box& box, std::unique_ptr<Box>& slot, int& count) {
    if (!slot) {
        slot = std::make_unique<Box>(); slot->kind = BoxKind::Text; slot->node = box.node; slot->part = (uint8_t)std::min(255, count++); static thread_local std::pair<std::shared_ptr<const Style>, std::shared_ptr<const Style>> last[16]; static thread_local int next = 0; std::shared_ptr<const Style> s; for (auto& l : last) if (l.first == box.style) s = l.second;  /* los textos de elementos con el mismo estilo comparten el suyo */ if (!s) { auto t = std::make_shared<Style>(); t->inheritFrom(*box.style); t->display = Display::Block; s = t; last[next++ % 16] = {box.style, s}; } slot->style = s; slot->viewKind = ViewKind::Text;
        auto& t = slot->text; t.align = s->textAlign; t.lineHeight = s->lineHeightPx(); t.wrap = s->whiteSpace != WhiteSpace::NoWrap && s->whiteSpace != WhiteSpace::Pre; t.breakAnywhere = s->overflowWrap != OverflowWrap::Normal || s->wordBreak;
        t.ellipsis = box.style->textEllipsis && box.style->overflowX != Overflow::Visible; t.selectable = s->userSelect && s->pointerEvents;  /* un texto seleccionable atrapa el toque: con pointer-events:none tiene que pasar a lo de debajo */ if (box.kids.empty() && box.part == 0) slot->indent = s->textIndent; for (const Node* p = box.node; p; p = p->flat()) if (p->selection) { t.selBack = p->selection->background; t.selText = p->selection->color; break; }
    }
    return *slot;
}
TextRun Layout::run(const Style& s, uint32_t node, uint8_t deco, Color bg) { return runFor(s, node, deco, bg); } bool Layout::look(const TextRun& a, const TextRun& b) { return sameLook(a, b); }
static void trackText(Box& tb, bool space, const Node* n, const Style& st) {  // repite las reglas de espacios de addText
    int flat = 0; for (auto& r : tb.text.runs) flat += len16(r.text); WhiteSpace ws = st.whiteSpace; bool pre = ws == WhiteSpace::Pre || ws == WhiteSpace::PreWrap; int src = 0, start = -1, from = 0; auto cut = [&](int end) { if (start >= 0 && end > start) tb.map.push_back({n->id, start, from, end - start}); start = -1; };
    for (size_t i = 0; i < n->data.size();) { unsigned char c = n->data[i]; size_t k = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1; int u = k == 4 ? 2 : 1, w = u; bool sp = c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '\f', nl = c == '\n' && ws == WhiteSpace::PreLine, keep = pre ? c != '\r' : !sp || nl || !space; if (pre && c == '\t') w = 4; if (keep) { if (start < 0) { start = src; from = flat; } flat += w; space = sp && !pre; if (w != u) { cut(src + u); } } else cut(src); src += u; i += k; } cut(src);
}
static void addText(Box& tb, bool& lastSpace, std::string s, const Style& st, uint32_t node, uint8_t deco, Color bg) {
    WhiteSpace ws = st.whiteSpace; std::string o; o.reserve(s.size()); applyTransform(s, st.textTransform);
    if (ws == WhiteSpace::Pre || ws == WhiteSpace::PreWrap) { for (char c : s) if (c != '\r') { if (c == '\t') o += "    "; else o += c; } if (!o.empty()) lastSpace = o.back() == '\n'; }
    else for (char c : s) {
        if (c == '\n' && ws == WhiteSpace::PreLine) { while (!o.empty() && o.back() == ' ') o.pop_back(); o += '\n'; lastSpace = true; }
        else if (c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '\f') { if (!lastSpace) o += ' '; lastSpace = true; } else { o += c; lastSpace = false; }
    }
    if (o.empty()) return; TextRun r = runFor(st, node, deco, bg); r.text = std::move(o); auto& rs = tb.text.runs;
    if (!rs.empty() && sameLook(rs.back(), r)) rs.back().text += r.text; else rs.push_back(std::move(r));
}
static std::string contentText(const Style& s, const Node* n) {  // attr(x) va entre \x01
    std::string r; size_t i = 0; while (i < s.content.size()) { if (s.content[i] == 1) { size_t j = s.content.find('\x01', i + 1); r += n->attrOr(s.content.substr(i + 1, j - i - 1)); i = j + 1; } else r += s.content[i++]; } return r;
}
std::string Layout::hintOf(const Style& s, const Node* n) { return contentText(s, n); }
std::unique_ptr<Box> Layout::single(Node* n) { if (!n->style) return nullptr; auto b = makeBox(n, n->style, 0); buildChildren(*b, n); return b; }
void Layout::pseudo(Box& box, Node* n, InlineCtx& ic, bool before, uint8_t deco) {
    auto& s = before ? n->before : n->after; if (!s || !s->hasContent || s->display == Display::None) return;
    std::string txt = contentText(*s, n);
    if (s->display == Display::Inline && s->position != Position::Absolute && s->position != Position::Fixed && box.kind != BoxKind::Flex && box.kind != BoxKind::Grid) { if (!txt.empty()) addText(inlineBox(box, ic.box, ic.count), ic.lastSpace, txt, *s, n->id, deco, s->background); return; }
    auto b = makeBox(n, s, before ? 1 : 2);
    if (!txt.empty()) { std::unique_ptr<Box> t; int c = 3; bool ls = true; addText(inlineBox(*b, t, c), ls, txt, *s, n->id, 0, Color()); t->part = before ? 254 : 255; if (!t->text.runs.empty()) { t->parent = b.get(); b->kids.push_back(std::move(t)); } }
    if (s->position == Position::Absolute || s->position == Position::Fixed) { b->placeholderParent = &box; b->parent = &box; if (ic.box) ic.pending.push_back(std::move(b)); else box.kids.push_back(std::move(b)); return; }
    if (isInlineLevel(s->display) && box.kind != BoxKind::Flex && box.kind != BoxKind::Grid) {
        Box& tb = inlineBox(box, ic.box, ic.count); TextRun r = runFor(*s, n->id, 0, Color()); r.text = "\xEF\xBF\xBC"; r.attachment = (int)tb.attach.size(); tb.text.runs.push_back(r); tb.text.attachments.push_back({}); tb.attach.push_back(b.get()); b->parent = &tb; tb.kids.push_back(std::move(b)); ic.lastSpace = false;
    } else { flush(box, ic); b->parent = &box; box.kids.push_back(std::move(b)); }
}
// Caja de la actualización anterior si ni el elemento ni sus descendientes cambiaron. Conserva las medidas ya calculadas.
std::unique_ptr<Box> Layout::take(Node* n) {
    if (!reuse || n->ldirty || n->ldesc) return nullptr; auto it = reuse->find(n); if (it == reuse->end()) return nullptr; Box* b = it->second; if (b->style != n->style || b->part || (b->style->display == Display::ListItem && b->style->listStyle == ListStyle::Decimal)) return nullptr;
    if (b->kind == BoxKind::TableRow || b->kind == BoxKind::TableGroup) for (auto& k : b->kids) { if (!k || !k->node) return nullptr; if (k->kind == BoxKind::TableRow) for (auto& c : k->kids) if (!c || !c->node) return nullptr; }  // las celdas anónimas dependen de la tabla que las contiene
    Box* o = b->owner(); if (!o) return nullptr; auto& v = o->kids; size_t i = b->at; if (i >= v.size() || v[i].get() != b) for (i = 0; i < v.size() && v[i].get() != b;) i++; if (i == v.size()) return nullptr; auto r = std::move(v[i]); r->parent = r->placeholderParent = r->cb = nullptr; r->anchor = 0; return r;
}
void Layout::collect(Box& box, Node* n, InlineCtx& ic, const Style& st, uint8_t deco, Color bg) {
    bool item = box.kind == BoxKind::Flex || box.kind == BoxKind::Grid;
    for (auto* c : n->shown()) {
        if (c->isText) {
            if (!item && !ic.box && ic.lastSpace && st.whiteSpace != WhiteSpace::Pre && st.whiteSpace != WhiteSpace::PreWrap && std::all_of(c->data.begin(), c->data.end(), [](char k) { return strchr(" \n\t\r\f", k) != nullptr; })) continue;
            if (track) trackText(inlineBox(box, ic.box, ic.count), ic.lastSpace, c, st);
            addText(inlineBox(box, ic.box, ic.count), ic.lastSpace, c->data, st, n->id, deco, bg); continue;  // en flex y grid, los textos seguidos forman un solo elemento
        }
        if (!c->style) continue; const auto& s = c->style;
        if (c->tag == "br") { Box& tb = inlineBox(box, ic.box, ic.count); auto& rs = tb.text.runs; if (!rs.empty() && rs.back().attachment < 0) while (!rs.back().text.empty() && rs.back().text.back() == ' ') rs.back().text.pop_back(); TextRun r = runFor(st, n->id, deco, bg); r.text = "\n"; if (!rs.empty() && sameLook(rs.back(), r)) rs.back().text += "\n"; else rs.push_back(r); ic.lastSpace = true; continue; }
        if (s->display == Display::None || s->display == Display::TableColumn) continue;
        if (s->display == Display::Contents) { pseudo(box, c, ic, true, deco); collect(box, c, ic, *s, deco, bg); pseudo(box, c, ic, false, deco); continue; }
        bool out = s->position == Position::Absolute || s->position == Position::Fixed;
        bool atomic = isReplacedTag(c->tag) || isControlTag(c->tag);
        if (s->display == Display::Inline && !atomic && !out && !item) {  // inline = rango dentro del texto del bloque
            uint8_t d = deco | s->textDecoration; Color b2 = s->background.transparent() ? bg : s->background;
            float pad = s->padding[3].resolveOr(0, 0), padR = s->padding[1].resolveOr(0, 0), ml = s->margin[3].resolveOr(0, 0) + s->border(3), mr = s->margin[1].resolveOr(0, 0) + s->border(1);
            auto gap = [&](float w) { if (w <= 0) return; Box& tb = inlineBox(box, ic.box, ic.count); TextRun r = runFor(*s, c->id, 0, b2); r.text = "\xEF\xBF\xBC"; r.attachment = (int)tb.attach.size(); tb.text.runs.push_back(r); tb.text.attachments.push_back({w, 0, 0}); tb.attach.push_back(nullptr); };
            gap(pad + ml); pseudo(box, c, ic, true, d); collect(box, c, ic, *s, d, b2); pseudo(box, c, ic, false, d); gap(padR + mr); continue;
        }
        if (c->backdrop) { auto d = makeBox(c, c->backdrop, 251); d->placeholderParent = &box; d->parent = &box; if (ic.box) ic.pending.push_back(std::move(d)); else box.kids.push_back(std::move(d)); }
        auto b = take(c); if (!b) { b = makeBox(c, s, 0); buildChildren(*b, c); }
        if (out) { if (item) flush(box, ic); b->placeholderParent = &box; b->parent = &box; if (ic.box) ic.pending.push_back(std::move(b)); else box.kids.push_back(std::move(b)); continue; }
        if (!item && s->floating != Float::None && box.kind != BoxKind::Table && box.kind != BoxKind::TableRow) { if (ic.box) for (auto& r : ic.box->text.runs) b->anchor += (int)r.text.size(); b->parent = &box; box.kids.push_back(std::move(b)); continue; }  // el texto que sigue lo rodea
        if (!item && isInlineLevel(s->display)) {
            Box& tb = inlineBox(box, ic.box, ic.count); TextRun r = runFor(*s, c->id, 0, Color()); r.text = "\xEF\xBF\xBC"; r.attachment = (int)tb.attach.size(); tb.text.runs.push_back(r);
            tb.text.attachments.push_back({}); tb.attach.push_back(b.get()); b->parent = &tb; tb.kids.push_back(std::move(b)); ic.lastSpace = false; continue;
        }
        flush(box, ic); b->parent = &box; box.kids.push_back(std::move(b));
    }
}
void Layout::buildChildren(Box& b, Node* n) {
    if (editable(n) && (b.kind == BoxKind::Block || b.kind == BoxKind::Flex || b.kind == BoxKind::Grid)) { b.kind = BoxKind::Block; editor(b, n); return; }
    const std::string& t = n->tag; bool native = t == "table" ? b.style->appearance == Appearance::Auto : b.style->native();
    if (isReplacedTag(t)) { b.kind = BoxKind::Replaced; b.viewKind = t == "img" ? ViewKind::Image : ViewKind::Container; if (t == "img") { b.image = n->attrOr("src"); if (!b.image.empty()) { img.size(b.image, b.natW, b.natH); if (img.isVector(b.image)) { b.viewKind = ViewKind::Canvas; if (b.natH > 0) b.natRatio = b.natW / b.natH; } } } else if (t == "video" || t == "audio") { b.viewKind = img.mediaKind(n); img.canvasSize(n, b.natW, b.natH, b.natRatio); } else if (t == "canvas" || t == "svg") { b.viewKind = ViewKind::Canvas; img.canvasSize(n, b.natW, b.natH, b.natRatio); } else if (t == "iframe") { b.natW = 300; b.natH = 150; } else { b.natW = 300; b.natH = 150; std::string w = "etiqueta no soportada: <" + t + ">"; if (std::find(warnings.begin(), warnings.end(), w) == warnings.end()) warnings.push_back(w); } return; }
    if (isControlTag(t)) {
        if (n->inputType() == "color") { b.kind = BoxKind::Block; b.viewKind = ViewKind::Button; *b.control = {}; b.control->native = false; b.control->enabled = !n->disabled(); auto s = std::make_shared<Style>(*b.style); Color c; s->background = parseColorString(n->value, c) ? c : Color::rgba(0, 0, 0); s->gradient.clear(); s->bgImage.clear(); b.style = s; return; }  // muestra el color; el clic abre el selector del sistema
        if (t == "button" && !native) { b.viewKind = ViewKind::Button; b.control->kind = ViewKind::Button; b.control->native = false; b.control->enabled = !n->disabled(); if (b.kind != BoxKind::Flex && b.kind != BoxKind::Grid) b.kind = BoxKind::Block; }
        else { setupControl(b, n); return; }
    }
    if (t == "table" && native && b.kind == BoxKind::Table) { TableData d; if (nativeTableOk(n, d)) { b.kind = BoxKind::NativeTable; b.viewKind = ViewKind::Table; *b.table = std::move(d); return; } }
    if (t == "li" && b.style->display == Display::ListItem && b.style->listStyle != ListStyle::None) {
        // El marcador es una caja absoluta a la izquierda del elemento, como list-style-position: outside.
        std::string mk; switch (b.style->listStyle) { case ListStyle::Decimal: { int i = 0; if (n->parent) { i = atoi(n->parent->attrOr("start", "1").c_str()) - 1; for (auto* k : n->parent->children) { if (k->tag == "li") i++; if (k == n) break; } } mk = std::to_string(i) + "."; break; } case ListStyle::Circle: mk = "◦"; break; case ListStyle::Square: mk = "▪"; break; default: mk = "•"; }
        auto s = std::make_shared<Style>(); s->inheritFrom(*b.style); s->display = Display::Block; s->position = Position::Absolute; s->whiteSpace = WhiteSpace::NoWrap; s->inset[1] = Length::percent(1); s->margin[1] = Length::fixed(b.style->fontSize * .45f); s->textAlign = TextAlign::Right; s->pointerEvents = false;
        auto m = makeBox(n, s, 253); std::unique_ptr<Box> tb; int c = 3; bool ls = true; addText(inlineBox(*m, tb, c), ls, mk, *s, n->id, 0, Color()); tb->part = 252; tb->parent = m.get(); m->kids.push_back(std::move(tb)); m->placeholderParent = &b; m->parent = &b; b.kids.push_back(std::move(m));
    }
    InlineCtx ic; pseudo(b, n, ic, true, 0); collect(b, n, ic, *b.style, b.style->textDecoration, Color()); pseudo(b, n, ic, false, 0); flush(b, ic);
    if (b.kind == BoxKind::Table) fixTable(b);
}
static std::string squeeze(const std::string& s) { std::string r; bool sp = true; for (char c : s) { if (strchr(" \n\t\r\f", c)) { if (!sp) r += ' '; sp = true; } else { r += c; sp = false; } } if (!r.empty() && r.back() == ' ') r.pop_back(); return r; }
/** ¿Es oscuro el fondo que un control tiene debajo? Con el tema equivocado, el borde de una casilla no se ve. */
static bool darkUnder(const Node* n, bool system) {
    for (const Node* p = n->parent; p; p = p->parent) { if (!p->style) continue; const Style& s = *p->style; auto luma = [&](Color c) { if (c.kind == Color::Current) c = s.color; return c.kind == Color::RGB && c.a > 127 ? c.r * .3f + c.g * .59f + c.b * .11f : -1.f; };
        if (!s.gradient.empty() && !s.gradient[0].stops.empty()) { float t = 0; int k = 0; for (auto& g : s.gradient[0].stops) if (float l = luma(g.color); l >= 0) { t += l; k++; } if (k) return t / k < 128; } if (float l = luma(s.background); l >= 0) return l < 128; if (s.background.kind == Color::System) return system; }
    return system;
}
void Layout::setupControl(Box& b, Node* n) {
    b.kind = BoxKind::Control; ControlState& c = *b.control; const Style& s = *b.style; const std::string& t = n->tag; std::string ty = n->inputType();
    c.enabled = !n->disabled(); c.native = s.native(); c.readOnly = n->has("readonly"); c.type = t == "input" ? ty : "text"; c.placeholder = n->attrOr("placeholder"); c.text = n->value;
    c.fontSize = s.fontSize; c.family = s.fontFamily; c.weight = s.fontWeight; c.italic = s.italic; c.color = s.color; c.tint = s.accentColor; c.align = s.textAlign; c.placeholderColor = n->placeholder; c.dark = darkUnder(n, env.dark);
    auto f = [&](const char* a, float d) { auto* v = n->attr(a); if (!v) return d; char* e; float x = strtof(v->c_str(), &e); return e == v->c_str() ? d : x; };
    if (t == "button" || ty == "button" || ty == "submit" || ty == "reset") { c.kind = ViewKind::Button; c.text = t == "button" ? squeeze(n->textContent()) : n->attrOr("value", ty == "submit" ? "Enviar" : ty == "reset" ? "Restablecer" : ""); std::string bt = lower(n->attrOr("type", "submit")); bool form = false; for (Node* f = n->parent; f; f = f->parent) form |= f->tag == "form"; c.primary = ty == "submit" || (t == "button" && bt == "submit" && (form || n->has("type"))); }
    else if (t == "textarea") { c.kind = ViewKind::TextArea; c.rows = (int)f("rows", 2); c.cols = (int)f("cols", 20); c.lineHeight = s.lineHeightPx(); }
    else if (t == "select") { c.kind = ViewKind::Select; Document::each(n, [&](Node* o) { if (o->tag == "option") { c.options.push_back(squeeze(o->attrOr("label", o->textContent()))); c.optionDisabled.push_back(o->has("disabled")); } }); c.selected = n->selected; }
    else if (t == "progress" || t == "meter") { c.kind = ViewKind::Progress; c.min = f("min", 0); c.max = f("max", 1); c.value = f("value", 0); c.indeterminate = t == "progress" && !n->has("value"); }
    else if (ty == "checkbox") { c.kind = n->has("switch") ? ViewKind::Switch : ViewKind::Checkbox; c.checked = n->checked; c.text.clear(); }
    else if (ty == "radio") { c.kind = ViewKind::Radio; c.checked = n->checked; c.text.clear(); }
    else if (ty == "range") { c.kind = ViewKind::Slider; c.min = f("min", 0); c.max = f("max", 100); c.step = f("step", 1); char* e; float v = strtof(n->value.c_str(), &e); c.value = e == n->value.c_str() ? c.min + (c.max - c.min) / 2 : std::clamp(v, c.min, std::max(c.min, c.max)); c.text.clear(); }
    else { c.kind = ViewKind::TextField; c.cols = (int)f("size", 20); }
    b.viewKind = c.kind;
}
// La tabla nativa solo acepta filas de texto. Si hay colspan, rowspan o controles, se usa el layout web.
bool Layout::nativeTableOk(Node* n, TableData& t) {
    std::string why; bool any = false;
    std::function<void(Node*, bool)> go = [&](Node* p, bool head) { for (auto* c : p->children) {
        if (c->isText || !c->style || c->style->display == Display::None) continue;
        if (c->tag == "thead") go(c, true); else if (c->tag == "tbody" || c->tag == "tfoot") go(c, false);
        else if (c->tag == "tr") {
            std::vector<std::string> cells; bool allTh = true;
            for (auto* d : c->children) { if (d->tag != "td" && d->tag != "th") continue; allTh &= d->tag == "th"; if (atoi(d->attrOr("colspan", "1").c_str()) > 1 || atoi(d->attrOr("rowspan", "1").c_str()) > 1) why = "colspan o rowspan";
                Document::each(d, [&](Node* k) { if (isControlTag(k->tag) || isReplacedTag(k->tag) || k->tag == "table" || (k->tag == "a" && k->has("href"))) why = "contenido interactivo o imágenes"; }); cells.push_back(squeeze(d->textContent())); }
            if (cells.empty()) continue; any = true;
            if ((head || allTh) && t.header.empty() && t.rows.empty()) t.header = cells; else { t.rows.push_back(cells); t.rowNodes.push_back(c->id); }
        } else if (c->tag == "caption") why = "caption"; } };
    go(n, false);
    if (!why.empty()) { std::string w = "tabla nativa no disponible (" + why + "); se usa el layout web"; if (std::find(warnings.begin(), warnings.end(), w) == warnings.end()) warnings.push_back(w); return false; }
    return any;
}
// Agrega las filas y celdas anónimas que falten.
void Layout::fixTable(Box& b) {
    auto anon = [&](Display d, BoxKind k, Box* p) { auto x = std::make_unique<Box>(); auto s = std::make_shared<Style>(); s->inheritFrom(*b.style); s->display = d; x->style = s; x->kind = k; x->parent = p; return x; };
    std::function<void(Box&)> rows = [&](Box& g) {
        std::vector<std::unique_ptr<Box>> out; Box* cur = nullptr;
        for (auto& k : g.kids) { bool ok = k->kind == BoxKind::TableRow || (&g == &b && k->kind == BoxKind::TableGroup) || k->style->display == Display::TableCaption || k->placeholderParent; if (ok) { cur = nullptr; out.push_back(std::move(k)); } else { if (!cur) { out.push_back(anon(Display::TableRow, BoxKind::TableRow, &g)); cur = out.back().get(); } k->parent = cur; cur->kids.push_back(std::move(k)); } }
        g.kids = std::move(out);
        for (auto& r : g.kids) { if (r->kind == BoxKind::TableGroup) rows(*r); if (r->kind != BoxKind::TableRow) continue; std::vector<std::unique_ptr<Box>> cs; Box* c2 = nullptr;
            for (auto& k : r->kids) { if (k->kind == BoxKind::TableCell || k->placeholderParent) { c2 = nullptr; if (k->node && k->part == 0) { k->colspan = std::clamp(atoi(k->node->attrOr("colspan", "1").c_str()), 1, 1000); k->rowspan = std::clamp(atoi(k->node->attrOr("rowspan", "1").c_str()), 1, 65534); } cs.push_back(std::move(k)); } else { if (!c2) { cs.push_back(anon(Display::TableCell, BoxKind::TableCell, r.get())); c2 = cs.back().get(); } k->parent = c2; c2->kids.push_back(std::move(k)); } }
            r->kids = std::move(cs); }
    };
    rows(b);
}
std::unique_ptr<Box> Layout::build(Node* root) { warnings.clear(); if (!root || !root->style || root->style->display == Display::None) return nullptr; auto b = makeBox(root, root->style, 0); buildChildren(*b, root); uint32_t q = 0; std::function<void(Box&)> num = [&](Box& k) { k.seq = q++; k.laid = false; k.abs.clear(); uint32_t i = 0; for (auto& c : k.kids) { c->at = i++; num(*c); } }; num(*b); return b; }
}  // namespace w2n
