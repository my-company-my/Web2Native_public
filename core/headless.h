// Web2Native — backend sin pantalla. Sirve para pruebas y para compilar .w2n: registra el árbol de vistas, no dibuja nada.
// Sus métricas de texto son fijas (cada carácter mide 1em, ascenso .8, descenso .2), iguales a las de la fuente Ahem.
#pragma once
#include <functional>
#include <cstdio>
#include <stdexcept>
#include <map>
#include "backend.h"
namespace w2n {
#ifdef W2N_CAIRO
std::shared_ptr<Surface2D> cairoSurface(int w, int h); std::shared_ptr<Surface2D> cairoDecode(const Blob& b);
#endif
using GlWindow = std::function<void*(ViewId, int w, int h, bool opaque)>;  // ventana nativa donde se muestra WebGL, o nullptr si todavía no existe
std::unique_ptr<GlContext> eglContext(GlWindow window = nullptr);  // core/gl_egl.cpp: Android y pruebas en Linux
class HeadlessBackend : public Backend {
public:
    explicit HeadlessBackend(const Env& e) : env(e) {}
    struct V { ViewKind kind; Rect frame; ViewStyle style; TextContent text; ControlState control; TableData table; std::string image; std::vector<ViewId> kids; float cw = 0, ch = 0; float inset[4] = {}; };
    Env env; bool approx = false;  // approx: anchos medios de una fuente de sistema (para exportar)
    std::map<ViewId, V> views; std::vector<ViewId> root; bool quiet = false, frame = false, woken = false; int calls = 0; std::vector<std::pair<double, uint32_t>> timers; double clock = 0;
    std::string clipboard, title, dir = "/tmp/w2n-headless"; std::vector<std::string> logs, opened, notes; std::vector<DialogRequest> dialogs; std::vector<MenuItem> menu; ViewId focused = 0; std::map<ViewId, std::pair<int, int>> sel;
    Env environment() override { return env; }
    void createView(ViewId i, ViewKind k) override { calls++; views[i].kind = k; } void destroyView(ViewId i) override { calls++; views.erase(i); }
    void setChildren(ViewId i, const std::vector<ViewId>& k) override { calls++; (i ? views.at(i).kids : root) = k; } void setFrame(ViewId i, Rect f, const float in[4]) override { calls++; auto& v = views.at(i); v.frame = f; for (int k = 0; k < 4; k++) v.inset[k] = in[k]; }
    void setStyle(ViewId i, const ViewStyle& s) override { calls++; views.at(i).style = s; } void setText(ViewId i, const TextContent& t) override { calls++; views.at(i).text = t; } void setControl(ViewId i, const ControlState& c) override { calls++; views.at(i).control = c; }
    void setImage(ViewId i, const std::string& k, const Blob&) override { views.at(i).image = k; } void setTable(ViewId i, const TableData& t) override { views.at(i).table = t; } void setContentSize(ViewId i, float w, float h) override { views.at(i).cw = w; views.at(i).ch = h; }
    void scrollTo(ViewId i, float x, float y, bool) override { char s[64]; snprintf(s, sizeof s, "scroll:%g,%g", x, y); if (views.at(i).kind != ViewKind::Scroll) throw std::runtime_error("scrollTo en una vista que no es de scroll"); notes.push_back(s); } void focus(ViewId i, bool on) override { focused = on ? i : 0; } void setSelection(ViewId i, int a, int b) override { sel[i] = {a, b}; }
    TextMetrics measureText(const TextContent& t, float maxW) override; ControlSize measureControl(const ControlState& c) override; ControlSize measureTable(const TableData& t, float w) override; bool imageSize(const std::string&, const Blob& d, float& w, float& h) override;
    int hitText(ViewId i, float x, float y) override; Color resolve(SysColor c) override; void registerFont(const FontFaceInfo&, const Blob&) override {}
    void requestFrame() override { frame = true; } void setTimer(uint32_t id, double ms) override { timers.push_back({clock + ms, id}); } void wake() override { woken = true; }
    void setTitle(const std::string& t) override { title = t; } void windowCommand(const std::string& c, float, float) override { notes.push_back("window:" + c); } void setMenu(const std::vector<MenuItem>& m) override { menu = m; }
    void pickColor(ViewId, const std::string& h, std::function<void(std::string, bool)> cb) override { notes.push_back("color:" + h); cb("#336699", true); } int alert(const std::string& k, const std::string& m, std::string&) override { notes.push_back(k + ":" + m); return 1; } void fileDialog(const DialogRequest& r) override { dialogs.push_back(r); } void notify(const std::string& t, const std::string& b) override { notes.push_back("notify:" + t + ":" + b); }
    std::string clipboardGet() override { return clipboard; } void clipboardSet(const std::string& s) override { clipboard = s; } void openUrl(const std::string& u) override { opened.push_back(u); } void openWindow(const std::string& p, const std::string&, float, float) override { opened.push_back("window:" + p); }
#ifdef W2N_CAIRO
    std::map<ViewId, std::shared_ptr<Surface2D>> surfaces; std::shared_ptr<Surface2D> createSurface(int w, int h) override { return cairoSurface(w, h); } std::shared_ptr<Surface2D> decodeImage(const Blob& b) override { return cairoDecode(b); } void setSurface(ViewId i, std::shared_ptr<Surface2D> s) override { surfaces[i] = s; } std::unique_ptr<GlContext> createGl() override { return eglContext(); }
#endif
    std::function<bool(uint32_t, const std::string&, const std::string&, std::string&, const SysReply&)> onSystem; bool system(uint32_t id, const std::string& op, const std::string& j, std::string d, const SysReply& r) override { return onSystem && onSystem(id, op, j, d, r); }
    std::string dataDir() override { return dir; } void log(const std::string& l, const std::string& m) override { logs.push_back(l + ": " + m); if (!quiet) fprintf(stderr, "%s: %s\n", l.c_str(), m.c_str()); }
};
bool sniffImage(const uint8_t* d, size_t n, float& w, float& h);  // PNG, JPEG, GIF y WebP
}  // namespace w2n
