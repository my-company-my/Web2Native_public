// Web2Native — pistas de sonido en vivo (micrófono, salida de Web Audio). Quien produce llama a push() desde su hilo; cada consumidor lee con su propio búfer.
#pragma once
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
namespace w2n {
struct PcmTrack {
    struct Reader { std::vector<float> ring; size_t head = 0, n = 0, chunk = 0; double frac = 0; bool primed = false; };  // en cuadros
    std::mutex m; int rate = 48000, ch = 1; bool enabled = true; std::vector<std::weak_ptr<Reader>> readers; std::map<uint32_t, std::function<void(const float*, int, int)>> taps;  // taps: grabadores
    std::shared_ptr<Reader> reader() { auto r = std::make_shared<Reader>(); std::lock_guard<std::mutex> l(m); readers.push_back(r); return r; }
    void push(const float* p, int frames, int c) {
        std::lock_guard<std::mutex> l(m); if (frames <= 0 || c <= 0) return; std::vector<float> z; if (!enabled) { z.assign((size_t)frames * c, 0); p = z.data(); } for (auto& t : taps) t.second(p, frames, c);
        for (size_t k = 0; k < readers.size();) { auto r = readers[k].lock(); if (!r) { readers.erase(readers.begin() + k); continue; } k++; size_t cap = (size_t)rate / 2; if (r->ring.size() != cap * ch) { r->ring.assign(cap * ch, 0); r->head = r->n = 0; } r->chunk = frames; for (int i = 0; i < frames; i++) { size_t w = (r->head + r->n) % cap; for (int j = 0; j < ch; j++) r->ring[w * ch + j] = p[i * c + std::min(j, c - 1)]; if (r->n < cap) r->n++; else r->head = (r->head + 1) % cap; } }
    }
    // Lee frames cuadros a outRate, con interpolación lineal si las frecuencias difieren. Sin datos suficientes entrega silencio y devuelve false.
    bool read(Reader& r, float* const* out, int frames, int outRate) {
        std::lock_guard<std::mutex> l(m); size_t cap = ch ? r.ring.size() / ch : 0; double step = (double)rate / outRate; size_t need = (size_t)(frames * step + r.frac) + 2; if (!cap) return false; if (!r.primed) { if (r.n < std::max(need, r.chunk * 2)) return false; r.primed = true; } if (r.n < need) { r.primed = false; return false; }
        size_t high = std::max<size_t>(rate / 8, r.chunk * 5); if (r.n > high) { size_t d = r.n - std::max(need, r.chunk * 2); r.head = (r.head + d) % cap; r.n -= d; }  // el reloj del productor va más rápido: se descarta el exceso
        double p = r.frac; for (int i = 0; i < frames; i++, p += step) { size_t a = (size_t)p; float f = (float)(p - a); size_t x = (r.head + a) % cap, y = (x + 1) % cap; for (int c = 0; c < ch; c++) out[c][i] = r.ring[x * ch + c] * (1 - f) + (f > 0 ? r.ring[y * ch + c] * f : 0); } size_t used = (size_t)p; r.frac = p - used; r.head = (r.head + used) % cap; r.n -= used; return true;
    }
};
struct PcmHub { std::mutex m; std::map<uint32_t, std::shared_ptr<PcmTrack>> all; std::shared_ptr<PcmTrack> get(uint32_t id, bool make = false) { std::lock_guard<std::mutex> l(m); auto& t = all[id]; if (!t && make) t = std::make_shared<PcmTrack>(); auto r = t; if (!r) all.erase(id); return r; } void drop(uint32_t id) { std::lock_guard<std::mutex> l(m); all.erase(id); } };
}  // namespace w2n
