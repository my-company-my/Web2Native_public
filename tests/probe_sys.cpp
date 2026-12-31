// Abre una app con reloj real sin pantalla y guarda los canvas. Uso: probe <app> <ms> [motor] [js al final]
#include "../core/app.h"
#include "../core/headless.h"
#include "../core/canvas.h"
#ifdef W2N_WINTEST
#include "../backends/windows/win_surface.h"
#include "../backends/windows/win_sys.h"
#endif
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>
#ifdef _WIN32
static int (*g_main_context_iteration)(void*, int) = nullptr;
#else
extern "C" int g_main_context_iteration(void*, int) __attribute__((weak));
#endif
#include "fake_system.h"
using namespace w2n;
#ifdef W2N_OPAL
namespace w2n::apple { std::shared_ptr<Surface2D> makeSurface(int w, int h); }
struct HB : HeadlessBackend { using HeadlessBackend::HeadlessBackend; std::shared_ptr<Surface2D> createSurface(int w, int h) override { return apple::makeSurface(w, h); } std::shared_ptr<Surface2D> decodeImage(const Blob& b) override { auto a = HeadlessBackend::decodeImage(b); if (!a) return a; std::string p((size_t)a->w * a->h * 4, 0); a->read(0, 0, a->w, a->h, (uint8_t*)p.data()); auto s = apple::makeSurface(a->w, a->h); s->write(0, 0, a->w, a->h, (const uint8_t*)p.data()); return s; } };
#elif defined(W2N_WINTEST)
namespace w2n::win { std::shared_ptr<Session> deviceSession(const std::string&, const UiHost&) { return nullptr; } }
struct HB : HeadlessBackend { using HeadlessBackend::HeadlessBackend; win::SysTable sys; bool system(uint32_t id, const std::string& op, const std::string& j, std::string d, const SysReply& r) override { return sys.run(id, op, j, std::move(d), r); } std::shared_ptr<Surface2D> createSurface(int w, int h) override { auto s = win::makeSurface(w, h); return s; } std::shared_ptr<Surface2D> decodeImage(const Blob& b) override { return win::decodeSurface(b); } std::unique_ptr<GlContext> createGl() override { return win::makeGl(); } std::map<ViewId, std::shared_ptr<Surface2D>> surfaces; void setSurface(ViewId i, std::shared_ptr<Surface2D> s) override { surfaces[i] = s; } bool decodeAudio(const uint8_t* p, size_t n, AudioData& o) override { return win::decodeAudio(p, n, o); } };
#else
using HB = HeadlessBackend;
#endif
int main(int c, char** v) { AppConfig cfg; std::string err; if (!openApp(v[1], c > 3 ? v[3] : "", cfg, err)) { std::cerr << err << "\n"; return 1; } Env e = platformEnv(Platform::Headless); e.width = 1200; e.height = 800; if (getenv("W")) e.width = atof(getenv("W")); if (getenv("H")) e.height = atof(getenv("H")); HB be(e); be.approx = true; auto fake = std::make_shared<FakeSystem>();
#ifndef W2N_WINTEST
    be.onSystem = [fake](uint32_t id, const std::string& op, const std::string& j, std::string& d, const SysReply& r) { return (*fake)(id, op, j, d, r); };
#endif
    Engine en(be, cfg.res, cfg.manifest); auto t0 = std::chrono::steady_clock::now(); auto ms = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }; en.load(cfg.page); en.flush(); std::cerr << "primera vista: " << ms() << " ms\n"; double end = atof(v[2]); int frames = 0; double worst = 0, sum = 0; while (ms() < end) { be.clock = ms(); bool any = false; for (size_t i = 0; i < be.timers.size();) if (be.timers[i].first <= be.clock) { uint32_t id = be.timers[i].second; be.timers.erase(be.timers.begin() + i); en.onTimer(id); any = true; } else i++; if (be.woken) { be.woken = false; en.onWake(); any = true; } if (be.frame) { be.frame = false; double a = ms(); en.onFrame(ms()); double d = ms() - a; worst = std::max(worst, d); sum += d; frames++; any = true; } if (!any) if (g_main_context_iteration) while (g_main_context_iteration(nullptr, 0)) {} std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
  std::cerr << "cuadros: " << frames << " media " << (frames ? sum / frames : 0) << " ms, peor " << worst << " ms, vistas " << be.views.size() << "\n"; if (c > 4) { std::string o; en.eval(v[4], o); if (!o.empty()) std::cerr << "eval: " << o << "\n"; }
#ifdef W2N_CAIRO  // solo con cairo hay superficies que volcar
  const char* out = getenv("OUT"); if (out) for (auto& s : be.surfaces) { std::string px((size_t)s.second->w * s.second->h * 4, 0); s.second->read(0, 0, s.second->w, s.second->h, (uint8_t*)px.data()); std::ofstream(std::string(out) + std::to_string(s.first) + ".png", std::ios::binary) << encodePng(s.second->w, s.second->h, (const uint8_t*)px.data()); }
#endif
}
