// Sistema simulado para las pruebas: puertos MIDI en bucle, un mando, un sensor Bluetooth, USB, serie, HID, cámara, micrófono y reproductor. No toca dispositivos reales.
#pragma once
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <thread>
#include "../core/backend.h"
#include "../core/json.h"
namespace w2n {
struct FakeSystem {
    struct S { std::string op; Json a; SysReply r; std::shared_ptr<std::atomic<bool>> live = std::make_shared<std::atomic<bool>>(true); std::string buf; int n = 0; double t = 0; bool on = false; }; std::map<uint32_t, S> all; std::vector<std::string> log; uint32_t picker = 0; std::string pick = "";
    static std::string q(const std::string& s) { return Json::quote(s); } static std::string qn(const Json& a, const std::string& x = "") { return "{\"q\":" + std::to_string((int)a["q"].num()) + (x.empty() ? "" : "," + x) + "}"; }
    bool operator()(uint32_t id, const std::string& op, const std::string& json, std::string& d, const SysReply& r) {
        Json a; Json::parse(json, a); if (op == ".closeAll") { for (auto& s : all) *s.second.live = false; all.clear(); return true; }
        if (op == ".close") { if (auto i = all.find(id); i != all.end()) { log.push_back("cierra " + i->second.op); *i->second.live = false; all.erase(i); } return true; }
        if (op[0] == '.') { if (auto i = all.find(id); i != all.end()) cmd(i->second, id, op.substr(1), a, d); return true; }
        S s; s.op = op; s.a = a; s.r = r; all[id] = s; auto live = s.live; log.push_back("abre " + op + " " + json);
        if (op == "midi.open") r("ports", R"({"ports":[{"id":"e1","in":true,"name":"Entrada","maker":"Prueba","version":"1"},{"id":"s1","in":false,"name":"Salida","maker":"Prueba","version":"1"}]})", "");
        else if (op == "pad.open") r("state", R"({"i":0,"name":"Mando","std":true,"axes":[0.5,0,0,-1],"buttons":[1,0,0.25],"rumble":true})", "");
        else if (op == "bt.available") r("ok", "{\"on\":true}", ""); else if (op == "bt.scan") { r("device", R"({"id":"AA:BB:CC","name":"Pulso 1","uuids":["0000180d-0000-1000-8000-00805f9b34fb"],"makers":[]})", ""); r("device", R"({"id":"DD:EE","name":"Otro","uuids":[],"makers":[76]})", ""); }
        else if (op == "pick.open") picker = id; else if (op == "bt.open") r("open", "{}", "");
        else if (op == "usb.list") r("ok", R"({"devices":[{"id":"u1","vid":4660,"pid":22136,"cls":0,"sub":0,"proto":0,"name":"Placa","maker":"W","serial":"9","ver":256,"usb":512,"configs":[{"value":1,"ifs":[{"n":0,"alts":[{"n":0,"cls":255,"sub":0,"proto":0,"eps":[{"n":1,"in":true,"type":2,"size":64},{"n":2,"in":false,"type":2,"size":64}]}]}]}]}]})", "");
        else if (op == "serial.list") r("ok", R"({"devices":[{"id":"p1","name":"USB serie","vid":9025,"pid":67}]})", ""); else if (op == "hid.list") r("ok", R"({"devices":[{"id":"h1","vid":1,"pid":2,"name":"Teclas","desc":"BQwJAaEBhQMVACUBdQGVAgnpCeqBApUGgQGFBJUIdQgJIJECwA=="}]})", ""); else if (op == "usb.open" || op == "serial.open" || op == "hid.open") r("open", "{}", "");
        else if (op == "media.list") r("ok", R"({"devices":[{"id":"m1","kind":"audioinput","label":"Mic"},{"id":"c1","kind":"videoinput","label":"Cam"}]})", "");
        else if (op == "media.open") { bool au = a["audio"].k == Json::Obj, vi = a["video"].k == Json::Obj; r("ready", std::string("{") + (au ? R"("audio":{"label":"Mic","device":"m1","rate":44100,"channels":1})" : "") + (au && vi ? "," : "") + (vi ? R"("video":{"label":"Cam","device":"c1","w":64,"h":48,"fps":30,"facing":"user"})" : "") + "}", ""); std::thread([r, live, au, vi] { double p = 0; for (int f = 0; *live; f++) { if (au) { std::string o(441 * 4, 0); for (int i = 0; i < 441; i++, p += 2 * 3.14159265358979 * 441 / 44100) { float v = .5f * (float)std::sin(p); memcpy(&o[i * 4], &v, 4); } r("pcm", "{}", std::move(o)); } if (vi && f % 3 == 0) { std::string o(64 * 48 * 4, 0); for (int i = 0; i < 64 * 48; i++) { o[i * 4] = (char)255; o[i * 4 + 1] = (char)(i % 64 * 4); o[i * 4 + 3] = (char)255; } r("frame", R"({"w":64,"h":48})", std::move(o)); } std::this_thread::sleep_for(std::chrono::milliseconds(10)); } }).detach(); }
        else if (op == "rec.open") r("start", "{}", ""); else if (op == "player.open") r("meta", R"({"dur":0.4,"w":32,"h":16})", "");
        else if (op == "notify.permission" || op == "perm.query") r("ok", "{\"state\":\"granted\"}", ""); else if (op == "notify.ask") r("ok", "{\"state\":\"granted\"}", ""); else if (op == "notify.show") { r("show", "{}", ""); r("click", "{}", ""); r("end", "{}", ""); } else if (op == "share") r("ok", "{}", ""); else if (op == "vibrate") r("ok", "{}", "");
        else if (op == "geo.open") r("pos", R"({"lat":25.67,"lon":-100.31,"acc":12,"ts":1000})", ""); else if (op == "wake.open" || op == "session.open") {} else if (op == "tts.voices") r("ok", R"({"voices":[{"id":"v1","name":"Ana","lang":"es-MX","local":true,"def":true}]})", "");
        else if (op == "tts.speak") { r("start", "{}", ""); r("word", "{\"i\":0,\"n\":4}", ""); r("end", "{}", ""); } else if (op == "stt.open") { r("start", "{}", ""); r("result", R"({"final":false,"alts":[{"t":"ho"}]})", ""); r("result", R"({"final":true,"alts":[{"t":"hola","c":0.9}]})", ""); r("end", "{}", ""); } else { all.erase(id); return false; } return true;
    }
    void cmd(S& s, uint32_t id, const std::string& c, const Json& a, std::string& d) {
        auto hex = [](const std::string& b) { std::string o; char t[4]; for (unsigned char x : b) { snprintf(t, 4, "%02x", x); o += t; } return o; }; if (c != "pcm" && c != "frame" && c != "items") log.push_back(s.op + " " + c + " " + (a["id"].k == Json::Str ? a["id"].s + " " : "") + hex(d).substr(0, 60));
        if (s.op == "midi.open" && c == "send") { s.r("msg", R"({"id":"e1","ago":0})", d); } else if (s.op == "pick.open" && c == "items" && a["items"].a.size()) s.r("ok", "{\"id\":" + q(pick.empty() ? a["items"].a[0]["id"].s : pick) + "}", "");
        else if (s.op == "bt.open") { if (c == "services") s.r("done", qn(a, R"("services":[{"uuid":"0000180d-0000-1000-8000-00805f9b34fb","primary":true,"chars":[{"h":1,"uuid":"00002a37-0000-1000-8000-00805f9b34fb","props":16,"descs":[{"h":2,"uuid":"00002902-0000-1000-8000-00805f9b34fb"}]},{"h":3,"uuid":"00002a38-0000-1000-8000-00805f9b34fb","props":10,"descs":[]}]},{"uuid":"0000180f-0000-1000-8000-00805f9b34fb","primary":true,"chars":[]}])"), ""); else if (c == "read") s.r("done", qn(a), std::string("\x01\x02", 2)); else if (c == "notify") { s.r("done", qn(a), ""); if (a["on"].boolean()) s.r("value", "{\"h\":1}", std::string("\0\x48", 2)); } else if (c == "write" && d == "x") s.r("fail", qn(a, R"("name":"NetworkError","message":"rechazado")"), ""); else s.r("done", qn(a), ""); }
        else if (s.op == "usb.open") { if (c == "xfer") a["in"].boolean() ? s.r("done", qn(a), "datos") : s.r("done", qn(a), ""); else if (c == "control" && a["req"].num() == 99) s.r("done", qn(a, "\"stall\":true"), ""); else s.r("done", qn(a), c == "control" ? std::string("\x07", 1) : ""); }
        else if (s.op == "serial.open") { if (c == "write") s.r("data", "{}", d); s.r("done", qn(a, c == "lines" ? "\"cts\":true" : ""), ""); } else if (s.op == "hid.open") { if (c == "send") s.r("report", "{\"id\":3}", d); s.r("done", qn(a), c == "getFeature" ? "\x05" : ""); }
        else if (s.op == "rec.open") { if (c == "pcm") s.n += (int)(d.size() / 4 / a["ch"].num(1)); else if (c == "frame") { s.t = a["t"].num(); s.buf += (char)d[0]; } else if (c == "stop") { std::string o = "MP4 audio " + std::string(s.n > 0 ? "sí" : "no") + " cuadros " + (s.buf.size() > 1 ? "sí" : "no") + " rojo " + (s.buf.size() && s.buf[0] == (char)255 ? "sí" : "no"); s.r("ok", "{}", o); all.erase(id); } }
        else if (s.op == "player.open") { if (c == "play") { s.r("state", R"({"s":"playing"})", ""); auto r = s.r; auto live = s.live; std::thread([r, live] { for (int i = 1; i <= 4 && *live; i++) { std::this_thread::sleep_for(std::chrono::milliseconds(100)); if (*live) r("time", "{\"t\":" + std::to_string(i * .1) + "}", ""); } if (*live) r("state", R"({"s":"ended"})", ""); }).detach(); } else if (c == "pause") s.r("state", R"({"s":"paused"})", ""); else if (c == "seek") s.r("state", R"({"s":"seeked"})", ""); }
        else if (s.op == "stt.open" && c == "stop") s.r("end", "{}", ""); else if (s.op == "session.open" && c == "set") for (auto& x : a["actions"].a) if (x.str() == "play") s.r("action", R"({"name":"play"})", "");
    }
};
}  // namespace w2n
