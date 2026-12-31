// Web2Native — servicios del sistema: sesiones y permisos.
#include "system.h"
#include "engine.h"
namespace w2n {
SysSessions::SysSessions(std::shared_ptr<SysLink> l, Deliver d) : s_(std::make_shared<State>()), link_(std::move(l)) { s_->deliver = std::move(d); }
SysSessions::~SysSessions() { std::set<uint32_t> l; { std::lock_guard<std::mutex> g(s_->m); l.swap(s_->live); s_->deliver = nullptr; } for (uint32_t id : l) { auto k = link_; link_->main([k, id] { if (k->be) k->be->system(id, ".close", "{}", "", {}); }); } }
uint32_t SysSessions::open(const std::string& op, std::string json, std::string data) {
    uint32_t id = SysLink::next(); { std::lock_guard<std::mutex> g(s_->m); s_->live.insert(id); } std::weak_ptr<State> w = s_;
    SysReply r = [w, id](const std::string& ev, const std::string& j, std::string d) { auto s = w.lock(); if (!s) return; std::lock_guard<std::mutex> g(s->m); if (!s->live.count(id) || !s->deliver) return; if (ev == "ok" || ev == "error" || ev == "end") s->live.erase(id); s->deliver(id, ev, j, std::move(d)); };
    auto k = link_; link_->main([k, id, op, json = std::move(json), data = std::move(data), r]() mutable { if (!k->be || !k->be->system(id, op, json, std::move(data), r)) r("error", "{\"name\":\"NotSupportedError\",\"message\":" + Json::quote("esta plataforma no ofrece " + op) + "}", ""); }); return id;
}
void SysSessions::send(uint32_t id, const std::string& c, std::string json, std::string data) { { std::lock_guard<std::mutex> g(s_->m); if (!s_->live.count(id)) return; } auto k = link_; link_->main([k, id, c, json = std::move(json), data = std::move(data)]() mutable { if (k->be) k->be->system(id, "." + c, json, std::move(data), {}); }); }
void SysSessions::close(uint32_t id) { { std::lock_guard<std::mutex> g(s_->m); if (!s_->live.erase(id)) return; } auto k = link_; link_->main([k, id] { if (k->be) k->be->system(id, ".close", "{}", "", {}); }); }

struct Origin { std::string scheme, host, port; bool ok = false; };
static Origin originOf(const std::string& u) {
    Origin o; size_t i = u.find("://"); if (i == std::string::npos) return o; o.scheme = lower(u.substr(0, i)); if (o.scheme == "ws") o.scheme = "http"; if (o.scheme == "wss") o.scheme = "https"; std::string h = u.substr(i + 3); h = h.substr(0, h.find_first_of("/?#\\")); size_t a = h.rfind('@'); if (a != std::string::npos) h = h.substr(a + 1); size_t c = h.rfind(':'); if (c != std::string::npos && h.find(']', c) == std::string::npos) { o.port = h.substr(c + 1); h = h.substr(0, c); }
    o.host = lower(h); if (!o.host.empty() && o.host.back() == '.') o.host.pop_back(); if (o.port.empty()) o.port = o.scheme == "https" ? "443" : "80"; o.ok = !o.host.empty() && (o.scheme == "http" || o.scheme == "https"); return o;
}
bool netAllowed(const Manifest& m, const std::string& url) {
    Origin u = originOf(url); if (!u.ok) return false; for (auto& p : m.permissions) { if (p == "net") return true; if (p.rfind("net:", 0) != 0) continue; std::string s = p.substr(4); bool any = s.find("://") == std::string::npos; Origin a = originOf(any ? "https://" + s : s); if (!a.ok || a.scheme != u.scheme || a.port != u.port) continue; if (a.host == u.host) return true; if (a.host.rfind("*.", 0) == 0) { std::string t = a.host.substr(1); if (u.host.size() > t.size() && u.host.compare(u.host.size() - t.size(), t.size(), t) == 0) return true; } } return false;
}
std::string missingPermission(const Manifest& m, const std::string& op, const std::string& json) {
    std::string k = op.substr(0, op.find('.')); auto need = [&](const std::string& p) { return m.allows(p) ? std::string() : p; }; Json j; Json::parse(json, j);
    if (k == "net" || (k == "player" && j["url"].k == Json::Str)) { std::string u = j["url"].str(); if (netAllowed(m, u)) return ""; Origin o = originOf(u); return o.ok ? "net:" + o.scheme + "://" + o.host + (o.port == (o.scheme == "https" ? "443" : "80") ? "" : ":" + o.port) : "net"; }
    if (k == "midi") { if (!m.allows("midi")) return "midi"; if (j["sysex"].boolean()) { for (auto& p : m.permissions) if (p == "midi:sysex") return ""; return "midi:sysex"; } return ""; }
    if (op == "media.open") { if (j["audio"].k == Json::Obj) if (auto p = need("microphone"); !p.empty()) return p; if (j["video"].k == Json::Obj) return need("camera"); return ""; }
    if (k == "bt") return need("bluetooth"); if (k == "usb" || k == "serial" || k == "hid") return need(k); if (k == "geo") return need("geolocation"); if (k == "stt") return need("speech"); if (k == "notify") return need("notification"); return "";
}
}  // namespace w2n
