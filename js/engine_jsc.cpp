// Web2Native — adaptador de JavaScriptCore del sistema (macOS e iOS). Usa la API de C, sin módulos ES.
#ifdef W2N_WITH_JSC
#include <JavaScriptCore/JavaScript.h>
#include <cstdlib>
#include <cstring>
#include "../core/js.h"
namespace w2n {
class Jsc : public JsEngine {
public:
    explicit Jsc(JsNative f) : fn(std::move(f)) {
        JSClassDefinition d = kJSClassDefinitionEmpty; d.className = "W2N"; d.callAsFunction = &Jsc::native; cls = JSClassCreate(&d); ctx = JSGlobalContextCreate(nullptr); JSObjectRef f2 = JSObjectMake(ctx, cls, this); set("__w2n", f2); set("__jsc", JSValueMakeBoolean(ctx, true));
    }
    ~Jsc() override { JSGlobalContextRelease(ctx); JSClassRelease(cls); }
    const char* name() const override { return "jsc"; }
    bool eval(const std::string& src, const std::string& file, bool module, std::string& err) override {
        if (module) { err = "JavaScriptCore no ofrece módulos ES en su API pública: usa el motor quickjs o une los módulos en un solo archivo"; return false; }
        S s(src), u(file); JSValueRef ex = nullptr; JSEvaluateScript(ctx, s, nullptr, u, 1, &ex); if (ex) err = describe(ex); return !ex;
    }
    JsVal call(const char* f, const std::vector<JsVal>& args, std::string& err) override {
        S n(f); JSObjectRef g = JSContextGetGlobalObject(ctx); JSValueRef v = JSObjectGetProperty(ctx, g, n, nullptr); if (!v || !JSValueIsObject(ctx, v)) return {}; std::vector<JSValueRef> a; for (auto& x : args) a.push_back(to(x)); JSValueRef ex = nullptr, r = JSObjectCallAsFunction(ctx, (JSObjectRef)v, g, a.size(), a.data(), &ex); if (ex) { err = describe(ex); return {}; } return keep(from(r));
    }
    void runJobs(std::string&) override {}  // JSC vacía las microtareas al volver de cada llamada
private:
    // JSStringCreateWithUTF8CString corta el texto en el primer NUL: se convierte a UTF-16.
    static JSStringRef make(const std::string& s) { if (s.find('\0') == std::string::npos) return JSStringCreateWithUTF8CString(s.c_str()); std::vector<JSChar> u; for (size_t i = 0; i < s.size();) { unsigned c = (uint8_t)s[i], n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; if (n > 1) { c &= 0xFF >> (n + 1); for (unsigned k = 1; k < n; k++) c = c << 6 | (i + k < s.size() ? (uint8_t)s[i + k] & 63 : 0); } i += n; if (c >= 0x10000) { c -= 0x10000; u.push_back((JSChar)(0xD800 + (c >> 10))); u.push_back((JSChar)(0xDC00 + (c & 1023))); } else u.push_back((JSChar)c); } return JSStringCreateWithCharacters(u.data(), u.size()); }
    struct S { JSStringRef r; explicit S(const std::string& s) : r(make(s)) {} ~S() { JSStringRelease(r); } operator JSStringRef() const { return r; } };
    JsNative fn; JSClassRef cls; JSGlobalContextRef ctx;
    void set(const char* k, JSValueRef v) { S n(k); JSObjectSetProperty(ctx, JSContextGetGlobalObject(ctx), n, v, kJSPropertyAttributeNone, nullptr); }
    static std::string str(JSContextRef c, JSValueRef v) { JSStringRef s = JSValueToStringCopy(c, v, nullptr); if (!s) return ""; std::string r(JSStringGetMaximumUTF8CStringSize(s), 0); size_t n = JSStringGetUTF8CString(s, r.data(), r.size()); r.resize(n ? n - 1 : 0); JSStringRelease(s); return r; }
    std::string describe(JSValueRef e) { std::string r = str(ctx, e); if (JSValueIsObject(ctx, e)) { S k("stack"); JSValueRef s = JSObjectGetProperty(ctx, (JSObjectRef)e, k, nullptr); if (s && JSValueIsString(ctx, s)) r += "\n" + str(ctx, s); } return r; }
    JSValueRef to(const JsVal& v) const { if (auto* b = std::get_if<bool>(&v)) return JSValueMakeBoolean(ctx, *b); if (auto* d = std::get_if<double>(&v)) return JSValueMakeNumber(ctx, *d); if (auto* s = std::get_if<std::string>(&v)) { S j(*s); return JSValueMakeString(ctx, j); } if (auto* y = std::get_if<Bytes>(&v)) { void* p = malloc(y->size ? y->size : 1); if (y->size) memcpy(p, y->data, y->size); JSValueRef ex = nullptr; auto r = JSObjectMakeArrayBufferWithBytesNoCopy(ctx, p, y->size, [](void* q, void*) { free(q); }, nullptr, &ex); return r ? (JSValueRef)r : JSValueMakeUndefined(ctx); } return JSValueMakeUndefined(ctx); }
    static JsVal conv(JSContextRef c, JSValueRef v) { switch (JSValueGetType(c, v)) { case kJSTypeBoolean: return JSValueToBoolean(c, v); case kJSTypeNumber: return JSValueToNumber(c, v, nullptr); case kJSTypeString: return str(c, v); case kJSTypeObject: { JSObjectRef o = (JSObjectRef)v; auto t = JSValueGetTypedArrayType(c, v, nullptr); if (t == kJSTypedArrayTypeNone) return {}; if (t == kJSTypedArrayTypeArrayBuffer) return Bytes((uint8_t*)JSObjectGetArrayBufferBytesPtr(c, o, nullptr), JSObjectGetArrayBufferByteLength(c, o, nullptr)); size_t n = JSObjectGetTypedArrayByteLength(c, o, nullptr); JSObjectRef b = JSObjectGetTypedArrayBuffer(c, o, nullptr); return Bytes(n && b ? (uint8_t*)JSObjectGetArrayBufferBytesPtr(c, b, nullptr) + JSObjectGetTypedArrayByteOffset(c, o, nullptr) : nullptr, n); } default: return {}; } }
    JsVal from(JSValueRef v) { return v ? conv(ctx, v) : JsVal(); }
    static JSValueRef native(JSContextRef c, JSObjectRef f, JSObjectRef, size_t n, const JSValueRef a[], JSValueRef* ex) {
        auto* s = (Jsc*)JSObjectGetPrivate(f); std::vector<JsVal> v; v.reserve(n); bool q = n && JSValueIsNumber(c, a[0]); for (size_t i = q ? 0 : 1; i < n; i++) v.push_back(conv(c, a[i])); static const std::string fast = "#"; try { if (q) return s->to(s->fn(fast, v)); return s->to(s->fn(n ? str(c, a[0]) : "", v)); } catch (const std::exception& e) { S m(e.what()); JSValueRef t = JSValueMakeString(c, m); *ex = JSObjectMakeError(c, 1, &t, nullptr); return JSValueMakeUndefined(c); }
    }
};
std::unique_ptr<JsEngine> makeJsc(JsNative f, JsModuleLoader) { return std::make_unique<Jsc>(std::move(f)); }
}  // namespace w2n
#endif
