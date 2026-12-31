// Web2Native — capa de motor de JavaScript. Cada motor solo implementa este contrato; el DOM vive en runtime.js.
#pragma once
#include <functional>
#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>
namespace w2n {
// Datos binarios. Como argumento es una vista de la memoria de JS, válida solo durante la llamada; como resultado se copia a un ArrayBuffer nuevo.
struct Bytes { uint8_t* data = nullptr; size_t size = 0; std::shared_ptr<std::string> own; Bytes() = default; Bytes(uint8_t* d, size_t n) : data(d), size(n) {} explicit Bytes(std::string s) : own(std::make_shared<std::string>(std::move(s))) { data = (uint8_t*)own->data(); size = own->size(); } };
using JsVal = std::variant<std::monostate, bool, double, std::string, Bytes>;
inline JsVal keep(JsVal v) { if (auto* b = std::get_if<Bytes>(&v); b && !b->own) return Bytes(std::string((char*)b->data, b->size)); return v; }  // copia la memoria de JS para que sobreviva al recolector
// La función nativa recibe el nombre de la operación. Con un número como primer argumento, op es "#" y el número va en args[0]: es la vía rápida de canvas y WebGL.
// Si lanza std::exception, el motor lanza un Error de JS.
using JsNative = std::function<JsVal(const std::string& op, std::vector<JsVal>& args)>;
using JsModuleLoader = std::function<bool(const std::string& path, std::string& src)>;
class JsEngine {
public:
    virtual ~JsEngine() = default;
    virtual const char* name() const = 0;
    virtual bool eval(const std::string& src, const std::string& file, bool module, std::string& err) = 0;
    virtual JsVal call(const char* globalFn, const std::vector<JsVal>& args, std::string& err) = 0;
    virtual void runJobs(std::string& err) = 0;  // microtareas (promesas)
};
// name: "quickjs", "jsc" o "v8". "system" elige jsc en Apple y v8 en Android/Windows. nullptr si no está compilado.
std::unique_ptr<JsEngine> makeJsEngine(const std::string& name, JsNative fn, JsModuleLoader mods);
std::string jsEnginesAvailable();
// Guiones que w2n package compiló a código máquina (js/aot.h). El motor los encuentra por el hash del tipo y del texto.
// tipo: 's' guion, 'm' módulo, 'f' función a partir de texto; en 'f', text empieza con los parámetros y '\n'.
std::string aotKey(char kind, const std::string& text);
// Scripts ya compilados para QuickJS. El .w2n los guarda con el nombre "\x01" + clave; la clave depende del texto, del nombre del archivo y de la versión del motor.
struct JsCode { const uint8_t* data = nullptr; size_t size = 0; std::shared_ptr<const void> own; };
std::string codeKey(std::string_view src, const std::string& file, bool module); void codeAdd(const std::string& key, JsCode c);
bool quickjsCompile(const std::string& src, const std::string& file, bool module, std::string& out);
std::unique_ptr<JsEngine> makeQuickJs(JsNative, JsModuleLoader);
std::unique_ptr<JsEngine> makeJsc(JsNative, JsModuleLoader);
std::unique_ptr<JsEngine> makeV8(JsNative, JsModuleLoader);
extern const char* const kCommonJs; extern const size_t kCommonJsLen;    // ventana y workers
extern const char* const kRuntimeJs; extern const size_t kRuntimeJsLen;  // DOM
extern const char* const kSystemJs; extern const size_t kSystemJsLen;    // dispositivos y sistema: se carga al usarla
extern const char* const kEditJs; extern const size_t kEditJsLen;        // Range, Selection y edición
extern const char* const kPlayerJs; extern const size_t kPlayerJsLen;    // <audio> y <video>
extern const char* const kMediaJs; extern const size_t kMediaJsLen;      // canvas, WebGL y audio
}  // namespace w2n
