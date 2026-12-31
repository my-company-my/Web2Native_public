// Web2Native — servicios del sistema en Windows (protocolo en core/system.h).
#pragma once
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include "../../core/engine.h"
#include "../../core/system.h"
namespace w2n::win {
// Hilo propio de una sesión: ejecuta las órdenes en serie. Al destruirlo se termina la orden en curso y se descartan las demás.
class Lane {
    struct S { std::mutex m; std::condition_variable cv; std::deque<std::function<void()>> q; bool stop = false; }; std::shared_ptr<S> s = std::make_shared<S>();
public:
    void post(std::function<void()> f) { { std::lock_guard<std::mutex> l(s->m); s->q.push_back(std::move(f)); } s->cv.notify_one(); }
    explicit Lane(std::function<void()> in = {}, std::function<void()> out = {}) { std::thread([s = s, in, out] { if (in) in(); for (;;) { std::function<void()> f; { std::unique_lock<std::mutex> l(s->m); s->cv.wait(l, [&] { return s->stop || !s->q.empty(); }); if (s->stop) { s->q.clear(); break; } f = std::move(s->q.front()); s->q.pop_front(); } f(); } if (out) out(); }).detach(); }
    ~Lane() { { std::lock_guard<std::mutex> l(s->m); s->stop = true; } s->cv.notify_one(); } Lane(const Lane&) = delete;
};
struct Session { uint32_t id = 0; SysReply reply; virtual ~Session() = default; virtual void open(const Json& a, std::string d) = 0; virtual void command(const std::string& c, const Json& a, std::string d) {} virtual std::shared_ptr<Surface2D> frame() { return nullptr; } void fail(const std::string& name, const std::string& msg) { reply("error", "{\"name\":" + Json::quote(name) + ",\"message\":" + Json::quote(msg) + "}", ""); }
    std::string tag(const Json& a, const std::string& extra = "") { char b[32]; snprintf(b, sizeof b, "{\"q\":%d", (int)a["q"].num()); return b + (extra.empty() ? "" : "," + extra) + "}"; } void done(const Json& a, const std::string& extra = "", std::string d = "") { reply("done", tag(a, extra), std::move(d)); } void bad(const Json& a, const std::string& name, const std::string& msg) { reply("fail", tag(a, "\"name\":" + Json::quote(name) + ",\"message\":" + Json::quote(msg)), ""); } };
std::shared_ptr<Session> netSession(const std::string& op);                          // win_net.cpp: WinHTTP
struct UiHost { std::function<void(std::function<void()>)> ui; std::function<void*()> hwnd; std::function<bool(uint32_t id, const std::string& op, const Json&, const SysReply&)> window; };  // window: lo que necesita XAML (selector, notificaciones, video)
std::shared_ptr<Session> deviceSession(const std::string& op, const UiHost& h);      // win_sys.cpp: WinRT
std::shared_ptr<Session> portSession(const std::string& op);                         // win_ports.cpp: USB, serie, HID y pantalla encendida, con Win32
std::shared_ptr<Session> mediaSession(const std::string& op, const UiHost& h);       // win_media.cpp: Media Foundation y WinRT
std::wstring wstr(const std::string& s); std::string ustr(const wchar_t* s, size_t n);
class SysTable {  // sesiones abiertas de una ventana
public:
    UiHost host; std::map<uint32_t, std::shared_ptr<Session>> all; ~SysTable() { all.clear(); }
    std::shared_ptr<Surface2D> frame(uint32_t id) { auto i = all.find(id); return i == all.end() ? nullptr : i->second->frame(); }
    bool run(uint32_t id, const std::string& op, const std::string& json, std::string data, const SysReply& r);
};
}  // namespace w2n::win
