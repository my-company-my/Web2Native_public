// Sonda: abre una app sin pantalla con reloj real. Uso: w2n_probe <carpeta> <ms> <motor> [canvas.rgba]
// La usa tests/web_vs_chromium.py.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>
#include <thread>
#include "../core/app.h"
#include "../core/headless.h"
#include "../core/webhost.h"
using namespace w2n;
struct Probe : HeadlessBackend {
    using HeadlessBackend::HeadlessBackend;
    std::atomic<bool> awake{false};
    void wake() override { awake = true; }
};
int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "uso: w2n_probe <carpeta> <ms> <motor>\n"); return 2; }
    AppConfig cfg; std::string err;
    if (!openApp(argv[1], argv[3], cfg, err)) { fprintf(stderr, "w2n_probe: %s\n", err.c_str()); return 1; }
    Probe be(platformEnv(Platform::Headless));
    Engine e(be, cfg.res, cfg.manifest);
    const double start = monotonicMs(), end = start + atof(argv[2]);
    be.clock = 0;
    if (!e.load(cfg.page)) { fprintf(stderr, "w2n_probe: no se pudo cargar %s\n", cfg.page.c_str()); return 1; }
    e.flush();
    double lastFrame = 0;
    while (monotonicMs() < end) {
        be.clock = monotonicMs() - start;
        if (be.awake.exchange(false)) { e.onWake(); e.flush(); }
        if (be.frame && be.clock - lastFrame >= 16) { be.frame = false; lastFrame = be.clock; e.onFrame(be.clock); e.flush(); }
        auto it = std::min_element(be.timers.begin(), be.timers.end());
        if (it != be.timers.end() && it->first <= be.clock) { auto t = *it; be.timers.erase(it); e.onTimer(t.second); e.flush(); continue; }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (argc > 4) {  // vuelca los píxeles del primer canvas (RGBA)
#ifdef W2N_CAIRO
        if (be.surfaces.empty()) { fprintf(stderr, "w2n_probe: no hay canvas\n"); return 1; }
        auto s = be.surfaces.begin()->second; std::vector<uint8_t> px(size_t(s->w) * s->h * 4);
        s->flush(); s->read(0, 0, s->w, s->h, px.data());
        std::ofstream(argv[4], std::ios::binary).write((const char*)px.data(), px.size());
        fprintf(stderr, "w2n_probe: canvas %dx%d\n", s->w, s->h);
#else
        fprintf(stderr, "w2n_probe: compilada sin cairo\n"); return 1;
#endif
    }
    return 0;
}
