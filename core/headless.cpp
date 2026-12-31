// Web2Native — métricas del backend sin pantalla.
#include "headless.h"
#include <algorithm>
#include <cstring>
namespace w2n {
bool sniffImage(const uint8_t* d, size_t n, float& w, float& h) {
    auto b16 = [&](size_t i) { return float(d[i] << 8 | d[i + 1]); };
    if (n > 24 && !memcmp(d, "\x89PNG", 4)) { w = float(d[16] << 24 | d[17] << 16 | d[18] << 8 | d[19]); h = float(d[20] << 24 | d[21] << 16 | d[22] << 8 | d[23]); return true; }
    if (n > 10 && !memcmp(d, "GIF8", 4)) { w = float(d[6] | d[7] << 8); h = float(d[8] | d[9] << 8); return true; }
    if (n > 4 && d[0] == 0xFF && d[1] == 0xD8) { size_t i = 2; while (i + 9 < n) { if (d[i] != 0xFF) { i++; continue; } uint8_t m = d[i + 1]; if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) { h = b16(i + 5); w = b16(i + 7); return true; } if (m == 0xFF || (m >= 0xD0 && m <= 0xD8)) { i += m == 0xFF ? 1 : 2; continue; } i += 2 + size_t(b16(i + 2)); } return false; }
    if (n > 30 && !memcmp(d, "RIFF", 4) && !memcmp(d + 8, "WEBP", 4)) { if (!memcmp(d + 12, "VP8X", 4)) { w = float(1 + (d[24] | d[25] << 8 | d[26] << 16)); h = float(1 + (d[27] | d[28] << 8 | d[29] << 16)); return true; } if (!memcmp(d + 12, "VP8 ", 4)) { w = float((d[26] | d[27] << 8) & 0x3FFF); h = float((d[28] | d[29] << 8) & 0x3FFF); return true; } if (!memcmp(d + 12, "VP8L", 4)) { uint32_t v = d[21] | d[22] << 8 | d[23] << 16 | (uint32_t)d[24] << 24; w = float((v & 0x3FFF) + 1); h = float((v >> 14 & 0x3FFF) + 1); return true; } }
    return false;
}
bool HeadlessBackend::imageSize(const std::string&, const Blob& d, float& w, float& h) { return sniffImage(d.data, d.size, w, h); }
TextMetrics HeadlessBackend::measureText(const TextContent& t, float maxW) {
    struct G { float w, asc, desc; int att; char c; }; std::vector<G> gs;
    for (auto& r : t.runs) { if (r.attachment >= 0) { auto& a = t.attachments[r.attachment]; gs.push_back({a.w, a.baseline, a.h - a.baseline, r.attachment, 'x'}); continue; } for (unsigned char c : r.text) if ((c & 0xC0) != 0x80) { float lh = t.lineHeight > 0 ? t.lineHeight : r.size, half = std::floor((lh - r.size) / 2); if (approx && t.lineHeight <= 0) half = r.size * .1f; gs.push_back({c == '\n' ? 0 : r.size * (approx ? c == ' ' || strchr("iljtfr.,:;'!|", c) ? .3f : c >= 'A' && c <= 'Z' ? .68f : .55f : 1) + r.letterSpacing, r.size * .8f + half + r.rise, r.size * .2f + (t.lineHeight > 0 ? lh - r.size - half : half) - r.rise, -1, (char)c}); } }
    TextMetrics m; m.attachments.resize(t.attachments.size()); float y = 0; size_t i = 0; bool wrap = maxW >= 0 && t.wrap; auto brk = [&](size_t k) { return gs[k].c == ' ' || gs[k].c == '\n' || gs[k].att >= 0; }; bool first = true, para = true; size_t np = 0;
    float strutH = t.runs.empty() ? 0 : t.runs[0].size, lh0 = t.lineHeight > 0 ? t.lineHeight : strutH * (approx ? 1.2f : 1);
    while (i < gs.size() || (!gs.empty() && i == gs.size() && gs[i - 1].c == '\n' && gs[i - 1].att < 0 && y > 0 && !first && false)) {
        const TextPara* P = np < t.paras.size() ? &t.paras[np] : nullptr; if (P && para) y += P->before; if (P) lh0 = P->line > 0 ? P->line : strutH * (approx ? 1.2f : 1); size_t s = i, last = i; float ind = P ? para ? P->first : P->left : first ? t.indent : 0, w = ind, lastW = ind; bool nl = false;
        while (i < gs.size()) {  // palabra a palabra
            if (gs[i].c == '\n' && gs[i].att < 0) { nl = true; last = i; lastW = w; i++; break; } size_t j = i; float ww = 0; if (gs[i].att >= 0) { ww = gs[i].w; j++; } else if (gs[i].c == ' ') { w += gs[i].w; i++; continue; } else while (j < gs.size() && !brk(j)) ww += gs[j++].w;
            if (wrap && w + ww > maxW + .01f && last > s) { i = last; while (i < gs.size() && gs[i].c == ' ' && gs[i].att < 0) i++; goto line; } if (wrap && t.breakAnywhere && w + ww > maxW + .01f) { size_t k = i; float q = w; while (k < j && (q + gs[k].w <= maxW + .01f || k == s)) q += gs[k++].w; i = last = k; lastW = q; goto line; }
            w += ww; i = j; last = j; lastW = w;
        }
        if (!nl && last < i && !t.wrap) { last = i; lastW = w; }
    line:
        float asc = std::floor((lh0 - strutH) / 2) + strutH * .8f, desc = lh0 - asc; for (size_t k = s; k < last; k++) { asc = std::max(asc, gs[k].asc); desc = std::max(desc, gs[k].desc); } float x = 0, avail = maxW >= 0 ? maxW : lastW; if (t.align == TextAlign::Center) x = std::max(0.f, (avail - lastW) / 2); else if (t.align == TextAlign::Right || t.align == TextAlign::End) x = std::max(0.f, avail - lastW);
        if (ind > 0 || ind < 0) x += t.align == TextAlign::End || t.align == TextAlign::Right ? 0 : ind; for (size_t k = s; k < last; k++) { if (gs[k].att >= 0) { auto& a = t.attachments[gs[k].att]; m.attachments[gs[k].att] = {x, y + asc - a.baseline, a.w, a.h}; } x += gs[k].w; }
        para = nl; if (nl) np++; if (first) m.firstBaseline = y + asc; first = false; m.lastBaseline = y + asc; y += asc + desc; m.w = std::max(m.w, lastW);
    }
    m.h = y; return m;
}
ControlSize HeadlessBackend::measureControl(const ControlState& c) {
    float f = c.fontSize, k = approx ? .55f : 1; size_t n = 0; auto len = [](const std::string& s) { size_t k = 0; for (unsigned char ch : s) k += (ch & 0xC0) != 0x80; return k; };
    switch (c.kind) { case ViewKind::Button: n = len(c.text); return {n * f * k + (c.native ? 24 : 0), f + (c.native ? 12 : 0), f * .8f + (c.native ? 6 : 0)}; case ViewKind::TextField: return {f * c.cols * .5f, f + (c.native ? 12 : 0), f * .8f + (c.native ? 6 : 0)}; case ViewKind::TextArea: return {f * c.cols * .5f, f * c.rows + (c.native ? 12 : 0), f * .8f};
        case ViewKind::Checkbox: case ViewKind::Radio: return {16, 16, 13}; case ViewKind::Switch: return {40, 22, 17}; case ViewKind::Select: for (auto& o : c.options) n = std::max(n, len(o)); return {n * f * k + 32, f + 12, f * .8f + 6}; case ViewKind::Slider: return {130, 20, 14}; case ViewKind::Progress: return {160, 6, 6}; default: return {0, 0, 0}; }
}
ControlSize HeadlessBackend::measureTable(const TableData& t, float w) { return {std::isfinite(w) ? w : 300, 28.f * (t.rows.size() + !t.header.empty()), 0}; }
int HeadlessBackend::hitText(ViewId i, float x, float y) {
    auto& t = views.at(i).text; int row = 0; float cx = 0, lh = t.lineHeight; for (size_t r = 0; r < t.runs.size(); r++) for (unsigned char c : t.runs[r].text) { if ((c & 0xC0) == 0x80) continue; float s = t.runs[r].size, h = lh > 0 ? lh : s; if (c == '\n' || cx + s > views.at(i).frame.w + .01f) { row++; cx = 0; if (c == '\n') continue; } if (y >= row * h && y < (row + 1) * h && x >= cx && x < cx + s) return (int)r; cx += s; } return -1;
}
Color HeadlessBackend::resolve(SysColor c) { bool d = env.dark; switch (c) { case SysColor::Canvas: case SysColor::Field: return d ? Color::rgba(30, 30, 30) : Color::rgba(255, 255, 255); case SysColor::Link: case SysColor::Accent: return Color::rgba(0, 122, 255); case SysColor::Separator: return Color::rgba(128, 128, 128, 64); case SysColor::SecondaryText: case SysColor::Placeholder: return Color::rgba(128, 128, 128); case SysColor::ButtonFace: case SysColor::Fill: return Color::rgba(128, 128, 128, 40); case SysColor::Selection: return Color::rgba(180, 213, 254); case SysColor::Error: return Color::rgba(255, 59, 48); default: return d ? Color::rgba(255, 255, 255) : Color::rgba(0, 0, 0); } }
}  // namespace w2n
