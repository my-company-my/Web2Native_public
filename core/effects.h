// Web2Native — filtros de CSS por software, para las plataformas sin un equivalente propio.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "style.h"
namespace w2n {
// Desenfoque gaussiano con tres pasadas de media móvil. px: RGBA o BGRA premultiplicado de w×h.
inline void blurPixels(uint8_t* px, int w, int h, float sigma) {
    if (sigma < .3f || w < 1 || h < 1) return; int box[3]; { double ideal = std::sqrt(12. * sigma * sigma / 3 + 1); int lo = (int)ideal; if (lo % 2 == 0) lo--; int m = (int)std::lround((12. * sigma * sigma - 3 * lo * lo - 12 * lo - 9) / (-4. * lo - 4)); for (int i = 0; i < 3; i++) box[i] = i < m ? lo : lo + 2; }
    std::vector<uint8_t> tmp((size_t)std::max(w, h) * 4); auto line = [&](uint8_t* p, int n, int step, int r) {
        uint32_t s[4] = {}; int d = 2 * r + 1; for (int i = 0; i < n; i++) std::copy(p + (size_t)i * step, p + (size_t)i * step + 4, &tmp[(size_t)i * 4]); for (int i = 0; i <= std::min(r, n - 1); i++) for (int c = 0; c < 4; c++) s[c] += tmp[(size_t)i * 4 + c];
        for (int i = 0; i < n; i++) { uint8_t* o = p + (size_t)i * step; for (int c = 0; c < 4; c++) o[c] = (uint8_t)((s[c] + d / 2) / d); if (i + r + 1 < n) for (int c = 0; c < 4; c++) s[c] += tmp[(size_t)(i + r + 1) * 4 + c]; if (i - r >= 0) for (int c = 0; c < 4; c++) s[c] -= tmp[(size_t)(i - r) * 4 + c]; } };
    for (int b : box) { int r = (b - 1) / 2; if (r < 1) continue; for (int y = 0; y < h; y++) line(px + (size_t)y * w * 4, w, 4, r); for (int x = 0; x < w; x++) line(px + (size_t)x * 4, h, w * 4, r); }
}
// Cuánto crece la imagen por los desenfoques y sombras, en px de CSS.
inline float effectPad(const std::vector<FilterStage>& st) { float p = 0; for (auto& s : st) if (!s.color) p += s.blur > 0 ? s.blur * 3 : s.blur < 0 ? s.drop.blur * 3 + std::max(std::fabs(s.drop.x), std::fabs(s.drop.y)) : 0; return std::ceil(p); }
// k: píxeles por px de CSS. bgr: los canales están en orden BGRA.
inline void applyStages(uint8_t* px, int w, int h, const std::vector<FilterStage>& st, float k, bool bgr = false) {
    size_t n = (size_t)w * h; int R = bgr ? 2 : 0, B = bgr ? 0 : 2; for (auto& s : st) {
        if (s.color) { for (size_t i = 0; i < n; i++) { uint8_t* p = px + i * 4; float a = p[3] / 255.f, c[4] = {a > 0 ? p[R] / 255.f / a : 0, a > 0 ? p[1] / 255.f / a : 0, a > 0 ? p[B] / 255.f / a : 0, a}, o[4]; for (int q = 0; q < 4; q++) { const float* m = s.m + q * 5; o[q] = std::clamp(m[0] * c[0] + m[1] * c[1] + m[2] * c[2] + m[3] * c[3] + m[4], 0.f, 1.f); } p[R] = (uint8_t)std::lround(o[0] * o[3] * 255); p[1] = (uint8_t)std::lround(o[1] * o[3] * 255); p[B] = (uint8_t)std::lround(o[2] * o[3] * 255); p[3] = (uint8_t)std::lround(o[3] * 255); } }
        else if (s.blur > 0) blurPixels(px, w, h, s.blur * k);
        else if (s.blur < 0) { std::vector<uint8_t> d(n * 4); int dx = (int)std::lround(s.drop.x * k), dy = (int)std::lround(s.drop.y * k); Color c = s.drop.color; for (int y = 0; y < h; y++) { int sy = y - dy; if (sy < 0 || sy >= h) continue; for (int x = 0; x < w; x++) { int sx = x - dx; if (sx < 0 || sx >= w) continue; unsigned a = px[((size_t)sy * w + sx) * 4 + 3] * c.a / 255; uint8_t* o = &d[((size_t)y * w + x) * 4]; o[R] = (uint8_t)(c.r * a / 255); o[1] = (uint8_t)(c.g * a / 255); o[B] = (uint8_t)(c.b * a / 255); o[3] = (uint8_t)a; } } blurPixels(d.data(), w, h, s.drop.blur * k); /* aquí el valor es la desviación, no el doble */ for (size_t i = 0; i < n * 4; i += 4) { unsigned ia = 255 - px[i + 3]; for (int q = 0; q < 4; q++) px[i + q] = (uint8_t)std::min(255u, px[i + q] + d[i + q] * ia / 255); } }
    }
}
}  // namespace w2n
