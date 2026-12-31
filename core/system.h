// Web2Native — servicios del sistema (red, MIDI, cámara, Bluetooth…). Un contrato único para las cuatro plataformas:
// JS abre una sesión con sys(op, json, datos). El backend responde con eventos desde cualquier hilo. "ok", "error" y "end" terminan la sesión.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include "backend.h"
namespace w2n {
struct Manifest;
// Enlace con el hilo principal. Lo comparten la ventana y sus workers.
struct SysLink {
    Backend* be = nullptr; std::function<void(std::function<void()>)> main;       // ejecuta en el hilo principal
    static uint32_t next() { static std::atomic<uint32_t> n{1}; return n++; }
};
// Sesiones de un motor de JS. Al destruirse cierra todas.
class SysSessions {
public:
    using Deliver = std::function<void(uint32_t id, std::string ev, std::string json, std::string data)>;  // se llama desde cualquier hilo
    SysSessions(std::shared_ptr<SysLink> l, Deliver d); ~SysSessions();
    uint32_t open(const std::string& op, std::string json, std::string data); void send(uint32_t id, const std::string& cmd, std::string json, std::string data); void close(uint32_t id);
private:
    struct State { std::mutex m; std::set<uint32_t> live; Deliver deliver; }; std::shared_ptr<State> s_; std::shared_ptr<SysLink> link_;
};
// Devuelve el permiso que falta para la operación, o "" si está permitida.
std::string missingPermission(const Manifest& m, const std::string& op, const std::string& json);
bool netAllowed(const Manifest& m, const std::string& url);                        // "net" permite todo; "net:https://api.ejemplo.com" y "net:https://*.ejemplo.com", un origen
}  // namespace w2n
