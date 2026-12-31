// Web2Native — operaciones nativas comunes a la ventana y a los workers, y ejecución de workers.
#pragma once
#include <atomic>
#include <mutex>
#include "engine.h"
#include "store.h"
#include "system.h"
namespace w2n {
struct BlobStore { std::mutex m; std::map<std::string, std::pair<std::string, std::shared_ptr<std::string>>> all; std::shared_ptr<std::string> get(const std::string& u, std::string* type = nullptr) { std::lock_guard<std::mutex> l(m); auto i = all.find(u); if (i == all.end()) return nullptr; if (type) *type = i->second.first; return i->second.second; } };
struct WebHost {
    std::shared_ptr<Resources> res; std::string base, dataDir; Platform platform = Platform::Headless; std::shared_ptr<BlobStore> blobs = std::make_shared<BlobStore>(); std::shared_ptr<const Manifest> man; std::shared_ptr<SysLink> link; std::shared_ptr<SysSessions> sys; std::shared_ptr<Store> store; Store& data();  // store: se abre con el primer uso
    bool op(const std::string& op, std::vector<JsVal>& a, JsVal& out);          // false: la operación no es común
    bool source(const std::string& url, std::string& src);                         // texto de un script de la app, blob: o data:
};
// Un worker es un hilo con su propio motor de JS. Solo intercambia mensajes serializados.
class WorkerThread {
public:
    using Post = std::function<void(const char* kind, std::string data)>;         // se llama desde el hilo del worker
    WorkerThread(WebHost h, std::string js, std::string url, std::string name, bool module, Post out); ~WorkerThread();
    void post(std::string data); void stop();
private:
    struct State; std::shared_ptr<State> s_;
};
std::string sanitizeUtf8(const uint8_t* p, size_t n, bool* ok = nullptr);         // cambia lo no válido por U+FFFD
bool inflateData(const std::string& format, const uint8_t* p, size_t n, std::string& out); std::string deflateData(const std::string& format, const uint8_t* p, size_t n);
std::string sha256(const uint8_t* p, size_t n);
bool base64Decode(std::string_view s, std::string& out); std::string base64Encode(const uint8_t* p, size_t n);
double monotonicMs();
std::string systemLanguage(); void setSystemLanguage(std::string tag);                // etiqueta BCP 47 («es-MX»). Android la entrega desde Java; en los demás sistemas se consulta. Se puede llamar desde cualquier hilo
}  // namespace w2n
