// Web2Native — adaptador de QuickJS (motor predeterminado en todas las plataformas).
#include <cstring>
#include <deque>
#include <mutex>
#include <unordered_map>
#include "../core/js.h"
#include "../core/webhost.h"
extern "C" {
#include "../third_party/quickjs/quickjs.h"
#include "../third_party/quickjs/aot/aot.h"
}
#include "aot.h"
#ifdef W2N_AOT_APP
extern "C" const W2nAotUnit w2n_aot_units[]; extern "C" const unsigned w2n_aot_count;
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <pthread.h>
#endif
namespace w2n {
// Pila para el JavaScript: 1 MB, o lo que tiene este hilo menos un margen para el código nativo que se llama desde JavaScript.
// En iOS el hilo principal tiene 1 MB y los demás 512 KB.
static size_t stackSize() {
    char here; uintptr_t low = 0, sp = (uintptr_t)&here; const size_t most = 1024 * 1024, margin = 192 * 1024;
#ifdef _WIN32
    ULONG_PTR lo, hi; GetCurrentThreadStackLimits(&lo, &hi); low = lo;
#elif defined(__APPLE__)
    low = (uintptr_t)pthread_get_stackaddr_np(pthread_self()) - pthread_get_stacksize_np(pthread_self());
#elif defined(__linux__)
    pthread_attr_t a; void* p = nullptr; size_t n = 0; if (!pthread_getattr_np(pthread_self(), &a)) { if (!pthread_attr_getstack(&a, &p, &n)) low = (uintptr_t)p; pthread_attr_destroy(&a); }
#endif
    if (!low || sp <= low) return 256 * 1024;
    size_t free = sp - low; return free > most + margin ? most : free > 2 * margin ? free - margin : free / 2;
}
std::string aotKey(char kind, const std::string& text) { std::string t = kind + text, d = sha256((const uint8_t*)t.data(), t.size()), r; for (int i = 0; i < 16; i++) { char h[3]; snprintf(h, 3, "%02x", (unsigned char)d[i]); r += h; } return r; }
static std::mutex gCodeLock; static std::unordered_map<std::string, JsCode> gCode; static std::unordered_map<std::string, int> gSeen;
static uint64_t fnv(const void* p, size_t n, uint64_t h = 14695981039346656037ull) { auto* b = (const uint8_t*)p; for (; n >= 8; n -= 8, b += 8) { uint64_t v; memcpy(&v, b, 8); h = (h ^ v) * 1099511628211ull; h ^= h >> 29; } while (n--) h = (h ^ *b++) * 1099511628211ull; return h; }
std::string codeKey(std::string_view src, const std::string& file, bool module) { static const std::string v = std::string("w2n1/") + JS_GetVersion(); uint64_t h = fnv(src.data(), src.size(), fnv(file.data(), file.size(), fnv(v.data(), v.size()))); char b[40]; snprintf(b, sizeof b, "%016llx%c%zx", (unsigned long long)h, module ? 'm' : 's', src.size()); return b; }
void codeAdd(const std::string& k, JsCode c) { std::lock_guard<std::mutex> g(gCodeLock); if (gCode.size() < 4096) gCode[k] = std::move(c); }
// Los primeros 8 bytes comprueban que los datos llegaron completos: JS_ReadObject no revisa su entrada.
static bool codeFind(const std::string& k, JsCode& c) { { std::lock_guard<std::mutex> g(gCodeLock); auto it = gCode.find(k); if (it == gCode.end()) return false; c = it->second; } uint64_t h; if (c.size < 9) return false; memcpy(&h, c.data, 8); c.data += 8; c.size -= 8; return h == fnv(c.data, c.size); }
static std::string codeOf(JSContext* ctx, JSValueConst v) { size_t n = 0; uint8_t* p = JS_WriteObject(ctx, &n, v, JS_WRITE_OBJ_BYTECODE); if (!p) { JS_FreeValue(ctx, JS_GetException(ctx)); return ""; } uint64_t h = fnv(p, n); std::string o((char*)&h, 8); o.append((char*)p, n); js_free(ctx, p); return o; }
// Función o módulo sin ejecutar: compilado de antes si existe, o a partir del texto.
static JSValue loadCode(JSContext* ctx, const std::string& src, const char* file, bool module) {
    std::string key; JsCode c; if (src.size() > 1500) { key = codeKey(src, file, module); if (codeFind(key, c)) { JS_SetReadSource(ctx, src.data(), src.size()); JSValue v = JS_ReadObject(ctx, c.data, c.size, JS_READ_OBJ_BYTECODE); JS_SetReadSource(ctx, nullptr, 0); if (!JS_IsException(v)) return v; JS_FreeValue(ctx, JS_GetException(ctx)); } }
    JSValue v = JS_Eval(ctx, src.c_str(), src.size(), file, (module ? JS_EVAL_TYPE_MODULE : JS_EVAL_TYPE_GLOBAL) | JS_EVAL_FLAG_COMPILE_ONLY);
    if (!key.empty() && !JS_IsException(v) && !strncmp(file, "w2n:", 4)) { bool again; { std::lock_guard<std::mutex> g(gCodeLock); again = gSeen[key]++ == 1; } if (again) { auto o = std::make_shared<std::string>(codeOf(ctx, v)); if (o->size() > 8) codeAdd(key, {(const uint8_t*)o->data(), o->size(), o}); } }  // workers e iframes repiten estos scripts
    return v;
}
bool quickjsCompile(const std::string& src, const std::string& file, bool module, std::string& out) { JSRuntime* rt = JS_NewRuntime(); JS_SetMaxStackSize(rt, 1024 * 1024); JSContext* c = JS_NewContext(rt); JS_SetModuleLoaderFunc(rt, nullptr, [](JSContext* c, const char* n, void*) -> JSModuleDef* { return JS_NewCModule(c, n, [](JSContext*, JSModuleDef*) { return 0; }); }, nullptr); JSValue v = JS_Eval(c, src.c_str(), src.size(), file.c_str(), (module ? JS_EVAL_TYPE_MODULE : JS_EVAL_TYPE_GLOBAL) | JS_EVAL_FLAG_COMPILE_ONLY); bool ok = !JS_IsException(v); if (ok) out = codeOf(c, v); else JS_FreeValue(c, JS_GetException(c)); JS_FreeValue(c, v); JS_FreeContext(c); JS_FreeRuntime(rt); return ok && out.size() > 8; }
class QuickJs : public JsEngine {
public:
    QuickJs(JsNative f, JsModuleLoader m) : fn(std::move(f)), mods(std::move(m)) {
        rt = JS_NewRuntime(); JS_SetMaxStackSize(rt, stackSize()); ctx = JS_NewContext(rt); JS_SetContextOpaque(ctx, this);
        JS_SetModuleLoaderFunc(rt, &QuickJs::normalize, &QuickJs::loadModule, this);
        JS_SetHostPromiseRejectionTracker(rt, [](JSContext* c, JSValueConst p, JSValueConst reason, bool handled, void* o) { auto* s = (QuickJs*)o; if (!handled) s->rejected.push_back({JS_VALUE_GET_PTR(p), s->describe(JS_DupValue(c, reason))}); else for (size_t i = 0; i < s->rejected.size(); i++) if (s->rejected[i].first == JS_VALUE_GET_PTR(p)) { s->rejected.erase(s->rejected.begin() + i); break; } }, this);
        JSValue g = JS_GetGlobalObject(ctx); JS_SetPropertyStr(ctx, g, "__w2n", JS_NewCFunction(ctx, &QuickJs::native, "__w2n", 1)); JS_SetPropertyStr(ctx, g, "__w2nfn", JS_NewCFunction(ctx, &QuickJs::function, "__w2nfn", 2)); JS_FreeValue(ctx, g);
    }
    ~QuickJs() override { JS_FreeContext(ctx); JS_FreeRuntime(rt); }
    const char* name() const override { return "quickjs"; }
    bool eval(const std::string& src, const std::string& file, bool module, std::string& err) override {
        JSValue r;
        if (load(module ? 'm' : 's', src, src, file, r)) { if (!JS_IsException(r) && module && JS_ResolveModule(ctx, r) < 0) { JS_FreeValue(ctx, r); r = JS_EXCEPTION; } if (!JS_IsException(r)) r = JS_EvalFunction(ctx, r); }
#ifdef W2N_JS_AOT_ONLY
        else { err = notCompiled(file); return false; }
#else
        else { r = loadCode(ctx, src, file.c_str(), module); if (!JS_IsException(r)) { if (module && JS_ResolveModule(ctx, r) < 0) { JS_FreeValue(ctx, r); r = JS_EXCEPTION; } else r = JS_EvalFunction(ctx, r); } }
#endif
        if (JS_IsException(r)) { err = describe(JS_GetException(ctx)); return false; }
        if (module && JS_PromiseState(ctx, r) == JS_PROMISE_REJECTED) { err = describe(JS_PromiseResult(ctx, r)); rejected.clear(); JS_FreeValue(ctx, r); return false; }
        JS_FreeValue(ctx, r); return true;
    }
    JsVal call(const char* f, const std::vector<JsVal>& args, std::string& err) override {
        JSValue g = JS_GetGlobalObject(ctx), fnv = JS_GetPropertyStr(ctx, g, f); JsVal out; std::vector<JSValue> a; for (auto& x : args) a.push_back(to(x));
        if (JS_IsFunction(ctx, fnv)) { JSValue r = JS_Call(ctx, fnv, g, (int)a.size(), a.data()); if (JS_IsException(r)) err = describe(JS_GetException(ctx)); else out = keep(from(r)); JS_FreeValue(ctx, r); }
        for (auto& x : a) JS_FreeValue(ctx, x); JS_FreeValue(ctx, fnv); JS_FreeValue(ctx, g); return out;
    }
    void runJobs(std::string& err) override { JSContext* c; int n; while ((n = JS_ExecutePendingJob(rt, &c)) != 0) if (n < 0) err = describe(JS_GetException(c)); for (auto& r : rejected) err += (err.empty() ? "" : "\n") + r.second; rejected.clear(); }
private:
    std::deque<std::string> texts;  // Function.prototype.toString() lee de aquí el texto de las funciones compiladas
    static bool internal(const std::string& f) { return f == "w2n:common" || f == "w2n:runtime" || f == "w2n:media"; }
    // Carga un guion compilado con anticipación. text: el que se busca; src: el que ven las funciones con toString(). false: no está.
    bool load(char kind, const std::string& text, const std::string& src, const std::string& file, JSValue& out) {
#ifdef W2N_AOT_APP
        std::string k = aotKey(kind, internal(file) ? file : text); const W2nAotUnit* u = nullptr; for (unsigned i = 0; i < w2n_aot_count && !u; i++) if (k == w2n_aot_units[i].key) u = &w2n_aot_units[i]; if (!u) return false; const char* t = nullptr;
#ifndef W2N_JS_AOT_ONLY
        if (!internal(file)) { texts.push_back(src); t = texts.back().c_str(); }
#endif
        js_aot_bind(rt, u->table, u->count, t); out = JS_ReadObject(ctx, (const uint8_t*)u->code, u->size, JS_READ_OBJ_BYTECODE); js_aot_bind(rt, nullptr, 0, nullptr);
        if (kind == 'm' && !JS_IsException(out) && js_aot_set_module_name(ctx, (JSModuleDef*)JS_VALUE_GET_PTR(out), file.c_str())) { JS_FreeValue(ctx, out); out = JS_EXCEPTION; } return true;
#else
        return false;
#endif
    }
    static std::string notCompiled(const std::string& what) { return "la app se compiló con --js-aot-only y no puede ejecutar JavaScript que no estaba en el paquete: " + what; }
    static JSValue function(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* s = (QuickJs*)JS_GetContextOpaque(c); if (argc < 2) return JS_UNDEFINED; std::string p[2]; for (int i = 0; i < 2; i++) { size_t n; const char* t = JS_ToCStringLen(c, &n, argv[i]); if (!t) return JS_EXCEPTION; p[i].assign(t, n); JS_FreeCString(c, t); }
        JSValue r; if (s->load('f', p[0] + "\n" + p[1], aotFunction(p[0], p[1]), "", r)) return JS_IsException(r) ? r : JS_EvalFunction(c, r);
#ifdef W2N_JS_AOT_ONLY
        return JS_ThrowTypeError(c, "%s", notCompiled(p[1].substr(0, 80)).c_str());
#else
        return JS_UNDEFINED;
#endif
    }
    JSRuntime* rt; JSContext* ctx; JsNative fn; JsModuleLoader mods; std::vector<std::pair<void*, std::string>> rejected;
    JSValue to(const JsVal& v) { if (auto* b = std::get_if<bool>(&v)) return JS_NewBool(ctx, *b); if (auto* d = std::get_if<double>(&v)) return JS_NewNumber(ctx, *d); if (auto* s = std::get_if<std::string>(&v)) return JS_NewStringLen(ctx, s->data(), s->size()); if (auto* y = std::get_if<Bytes>(&v)) return JS_NewArrayBufferCopy(ctx, y->data ? y->data : (const uint8_t*)"", y->size); return JS_UNDEFINED; }
    JsVal from(JSValueConst v) { if (JS_IsBool(v)) return (bool)JS_ToBool(ctx, v); if (JS_IsNumber(v)) { double d; JS_ToFloat64(ctx, &d, v); return d; } if (JS_IsString(v)) { size_t n; const char* s = JS_ToCStringLen(ctx, &n, v); std::string r(s ? s : "", s ? n : 0); JS_FreeCString(ctx, s); return r; }
        if (JS_IsObject(v)) { size_t n = 0; if (JS_GetTypedArrayType(v) >= 0) { size_t off = 0, len = 0, bpe = 0; JSValue b = JS_GetTypedArrayBuffer(ctx, v, &off, &len, &bpe); if (JS_IsException(b)) { JS_FreeValue(ctx, JS_GetException(ctx)); return {}; } uint8_t* p = JS_GetArrayBuffer(ctx, &n, b); JS_FreeValue(ctx, b); return Bytes(p ? p + off : nullptr, len); } if (JS_IsArrayBuffer(v)) { uint8_t* p = JS_GetArrayBuffer(ctx, &n, v); return Bytes(p, n); } }
        return {}; }
    std::string describe(JSValue e) {  // consume e
        std::string r; const char* s = JS_ToCString(ctx, e); if (s) { r = s; JS_FreeCString(ctx, s); } if (JS_IsError(e)) { JSValue st = JS_GetPropertyStr(ctx, e, "stack"); if (JS_IsString(st)) { const char* t = JS_ToCString(ctx, st); if (t) { r += std::string("\n") + t; JS_FreeCString(ctx, t); } } JS_FreeValue(ctx, st); } JS_FreeValue(ctx, e); while (!r.empty() && r.back() == '\n') r.pop_back(); return r.empty() ? "error desconocido" : r;
    }
    static JSValue native(JSContext* c, JSValueConst, int argc, JSValueConst* argv) {
        auto* s = (QuickJs*)JS_GetContextOpaque(c); std::vector<JsVal> a; a.reserve(argc); if (argc && JS_IsNumber(argv[0])) { for (int i = 0; i < argc; i++) a.push_back(s->from(argv[i])); try { static const std::string fast = "#"; return s->to(s->fn(fast, a)); } catch (const std::exception& e) { return JS_ThrowPlainError(c, "%s", e.what()); } } for (int i = 1; i < argc; i++) a.push_back(s->from(argv[i])); auto op = argc ? s->from(argv[0]) : JsVal(); auto* o = std::get_if<std::string>(&op); if (!o) return JS_ThrowTypeError(c, "operación no válida");
        try { return s->to(s->fn(*o, a)); } catch (const std::exception& e) { return JS_ThrowPlainError(c, "%s", e.what()); }
    }
    static char* normalize(JSContext* c, const char* base, const char* name, void*) {
        std::string b = base, n = name, p; if (n[0] == '.') { std::string d = b.substr(0, b.rfind('/') == std::string::npos ? 0 : b.rfind('/') + 1) + n; std::vector<std::string> o; size_t i = 0; while (i <= d.size()) { size_t j = d.find('/', i); if (j == std::string::npos) j = d.size(); std::string k = d.substr(i, j - i); if (k == "..") { if (!o.empty()) o.pop_back(); } else if (!k.empty() && k != ".") o.push_back(k); i = j + 1; } for (auto& k : o) p += (p.empty() ? "" : "/") + k; } else p = n[0] == '/' ? n.substr(1) : n; return js_strdup(c, p.c_str());
    }
    static JSModuleDef* loadModule(JSContext* c, const char* name, void* o) {
        auto* s = (QuickJs*)o; std::string src; if (!s->mods(name, src)) { JS_ThrowReferenceError(c, "no se encontró el módulo '%s'", name); return nullptr; } JSValue v;
        if (!s->load('m', src, src, name, v)) {
#ifdef W2N_JS_AOT_ONLY
            JS_ThrowTypeError(c, "%s", notCompiled(name).c_str()); return nullptr;
#else
            v = loadCode(c, src, name, true);
#endif
        }
        if (JS_IsException(v)) return nullptr; auto* m = (JSModuleDef*)JS_VALUE_GET_PTR(v); JS_FreeValue(c, v); return m;
    }
};
std::unique_ptr<JsEngine> makeQuickJs(JsNative f, JsModuleLoader m) { return std::make_unique<QuickJs>(std::move(f), std::move(m)); }
}  // namespace w2n
