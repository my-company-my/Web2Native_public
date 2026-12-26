// Web2Native — adaptador de QuickJS (motor predeterminado en todas las plataformas).
#include <cstring>
#include "../core/js.h"
extern "C" {
#include "../third_party/quickjs/quickjs.h"
}
namespace w2n {
class QuickJs : public JsEngine {
public:
    QuickJs(JsNative f, JsModuleLoader m) : fn(std::move(f)), mods(std::move(m)) {
        rt = JS_NewRuntime(); JS_SetMaxStackSize(rt, 1024 * 1024); ctx = JS_NewContext(rt); JS_SetContextOpaque(ctx, this);
        JS_SetModuleLoaderFunc(rt, &QuickJs::normalize, &QuickJs::loadModule, this);
        JS_SetHostPromiseRejectionTracker(rt, [](JSContext* c, JSValueConst p, JSValueConst reason, bool handled, void* o) { auto* s = (QuickJs*)o; if (!handled) s->rejected.push_back({JS_VALUE_GET_PTR(p), s->describe(JS_DupValue(c, reason))}); else for (size_t i = 0; i < s->rejected.size(); i++) if (s->rejected[i].first == JS_VALUE_GET_PTR(p)) { s->rejected.erase(s->rejected.begin() + i); break; } }, this);
        JSValue g = JS_GetGlobalObject(ctx); JS_SetPropertyStr(ctx, g, "__w2n", JS_NewCFunction(ctx, &QuickJs::native, "__w2n", 1)); JS_FreeValue(ctx, g);
    }
    ~QuickJs() override { JS_FreeContext(ctx); JS_FreeRuntime(rt); }
    const char* name() const override { return "quickjs"; }
    bool eval(const std::string& src, const std::string& file, bool module, std::string& err) override {
        JSValue r = JS_Eval(ctx, src.c_str(), src.size(), file.c_str(), module ? JS_EVAL_TYPE_MODULE : JS_EVAL_TYPE_GLOBAL);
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
        auto* s = (QuickJs*)o; std::string src; if (!s->mods(name, src)) { JS_ThrowReferenceError(c, "no se encontró el módulo '%s'", name); return nullptr; } JSValue v = JS_Eval(c, src.c_str(), src.size(), name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY); if (JS_IsException(v)) return nullptr; auto* m = (JSModuleDef*)JS_VALUE_GET_PTR(v); JS_FreeValue(c, v); return m;
    }
};
std::unique_ptr<JsEngine> makeQuickJs(JsNative f, JsModuleLoader m) { return std::make_unique<QuickJs>(std::move(f), std::move(m)); }
}  // namespace w2n
