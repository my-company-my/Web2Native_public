// Web2Native — adaptador de V8 (Android y Windows, opcional).
#ifdef W2N_WITH_V8
#include <libplatform/libplatform.h>
#include <v8.h>
#include <cstring>
#include <map>
#include "../core/js.h"
namespace w2n {
using namespace v8;
static Platform* v8Platform() { static std::unique_ptr<Platform> p = [] { auto x = platform::NewDefaultPlatform(1); V8::InitializePlatform(x.get()); V8::Initialize(); return x; }(); return p.get(); }
class V8Js : public JsEngine {
public:
    V8Js(JsNative f, JsModuleLoader m) : fn(std::move(f)), mods(std::move(m)) {
        v8Platform(); alloc.reset(ArrayBuffer::Allocator::NewDefaultAllocator()); Isolate::CreateParams p; p.array_buffer_allocator = alloc.get(); iso = Isolate::New(p); iso->SetMicrotasksPolicy(MicrotasksPolicy::kExplicit); iso->SetData(0, this); In in(this);
        iso->SetPromiseRejectCallback([](PromiseRejectMessage m) { auto* s = (V8Js*)Isolate::GetCurrent()->GetData(0); if (m.GetEvent() == kPromiseRejectWithNoHandler) s->rejected.push_back({m.GetPromise()->GetIdentityHash(), s->describe(m.GetValue())}); else if (m.GetEvent() == kPromiseHandlerAddedAfterReject) for (size_t i = 0; i < s->rejected.size(); i++) if (s->rejected[i].first == m.GetPromise()->GetIdentityHash()) { s->rejected.erase(s->rejected.begin() + i); break; } });
        Local<ObjectTemplate> g = ObjectTemplate::New(iso); g->Set(iso, "__w2n", FunctionTemplate::New(iso, &V8Js::native)); ctx.Reset(iso, Context::New(iso, nullptr, g));
    }
    ~V8Js() override { cache.clear(); ctx.Reset(); iso->Dispose(); }
    const char* name() const override { return "v8"; }
    bool eval(const std::string& src, const std::string& file, bool module, std::string& err) override {
        In in(this); Local<Context> c = ctx.Get(iso); Context::Scope cs(c); TryCatch tc(iso); auto fail = [&] { err = tc.HasCaught() ? describe(tc.Exception()) : "error desconocido"; return false; };
        if (module) { Local<Module> m; if (!compile(src, file).ToLocal(&m)) return fail(); if (!m->InstantiateModule(c, &V8Js::resolve).FromMaybe(false)) return fail(); Local<Value> r; if (!m->Evaluate(c).ToLocal(&r)) return fail(); if (m->GetStatus() == Module::kErrored) { err = describe(m->GetException()); rejected.clear(); return false; } return true; }
        ScriptOrigin o(iso, s(file)); Local<Script> sc; Local<Value> r; if (!Script::Compile(c, s(src), &o).ToLocal(&sc) || !sc->Run(c).ToLocal(&r)) return fail(); return true;
    }
    JsVal call(const char* f, const std::vector<JsVal>& args, std::string& err) override {
        In in(this); Local<Context> c = ctx.Get(iso); Context::Scope cs(c); TryCatch tc(iso); Local<Value> v; if (!c->Global()->Get(c, s(f)).ToLocal(&v) || !v->IsFunction()) return {}; std::vector<Local<Value>> a; for (auto& x : args) a.push_back(to(x)); Local<Value> r; if (!v.As<Function>()->Call(c, c->Global(), (int)a.size(), a.data()).ToLocal(&r)) { err = tc.HasCaught() ? describe(tc.Exception()) : "error"; return {}; } return keep(from(r));
    }
    void runJobs(std::string& err) override { In in(this); Local<Context> c = ctx.Get(iso); Context::Scope cs(c); iso->PerformMicrotaskCheckpoint(); while (platform::PumpMessageLoop(v8Platform(), iso)) {} for (auto& r : rejected) err += (err.empty() ? "" : "\n") + r.second; rejected.clear(); }
private:
    struct In { Isolate::Scope a; HandleScope b; explicit In(V8Js* s) : a(s->iso), b(s->iso) {} };
    JsNative fn; JsModuleLoader mods; std::unique_ptr<ArrayBuffer::Allocator> alloc; Isolate* iso; Global<Context> ctx; std::vector<std::pair<int, std::string>> rejected; std::map<std::string, Global<Module>> cache; std::multimap<int, std::string> paths;
    Local<String> s(const std::string& x) { return String::NewFromUtf8(iso, x.data(), NewStringType::kNormal, (int)x.size()).ToLocalChecked(); }
    std::string str(Local<Value> v) { String::Utf8Value u(iso, v); return *u ? std::string(*u, u.length()) : ""; }
    std::string describe(Local<Value> e) { Local<Context> c = iso->GetCurrentContext(); Local<Value> st; if (e->IsObject() && e.As<Object>()->Get(c, s("stack")).ToLocal(&st) && st->IsString()) return str(st); return str(e); }
    Local<Value> to(const JsVal& v) { if (auto* b = std::get_if<bool>(&v)) return Boolean::New(iso, *b); if (auto* d = std::get_if<double>(&v)) return Number::New(iso, *d); if (auto* x = std::get_if<std::string>(&v)) return s(*x); if (auto* y = std::get_if<Bytes>(&v)) { auto b = ArrayBuffer::New(iso, y->size); if (y->size) memcpy(b->GetBackingStore()->Data(), y->data, y->size); return b; } return Undefined(iso); }
    JsVal from(Local<Value> v) { if (v->IsBoolean()) return v->BooleanValue(iso); if (v->IsNumber()) return v.As<Number>()->Value(); if (v->IsString()) return str(v); if (v->IsArrayBufferView()) { auto w = v.As<ArrayBufferView>(); size_t n = w->ByteLength(); if (!n) return Bytes(nullptr, 0); return Bytes((uint8_t*)w->Buffer()->GetBackingStore()->Data() + w->ByteOffset(), n); } if (v->IsArrayBuffer()) { auto b = v.As<ArrayBuffer>()->GetBackingStore(); return Bytes((uint8_t*)b->Data(), b->ByteLength()); } return {}; }
    static void native(const FunctionCallbackInfo<Value>& i) { auto* t = (V8Js*)i.GetIsolate()->GetData(0); std::vector<JsVal> a; a.reserve(i.Length()); bool q = i.Length() && i[0]->IsNumber(); for (int k = q ? 0 : 1; k < i.Length(); k++) a.push_back(t->from(i[k])); static const std::string fast = "#"; try { if (q) { i.GetReturnValue().Set(t->to(t->fn(fast, a))); return; } i.GetReturnValue().Set(t->to(t->fn(i.Length() ? t->str(i[0]) : "", a))); } catch (const std::exception& e) { t->iso->ThrowException(Exception::Error(t->s(e.what()))); } }
    MaybeLocal<Module> compile(const std::string& src, const std::string& file) { ScriptOrigin o(iso, s(file), 0, 0, false, -1, Local<Value>(), false, false, true); ScriptCompiler::Source q(s(src), o); auto m = ScriptCompiler::CompileModule(iso, &q); Local<Module> l; if (m.ToLocal(&l)) { cache[file].Reset(iso, l); paths.insert({l->GetIdentityHash(), file}); } return m; }
    static MaybeLocal<Module> resolve(Local<Context> c, Local<String> spec, Local<FixedArray>, Local<Module> ref) {
        auto* t = (V8Js*)c->GetIsolate()->GetData(0); std::string base, n = t->str(spec); auto rg = t->paths.equal_range(ref->GetIdentityHash()); for (auto i = rg.first; i != rg.second; ++i) if (t->cache[i->second] == ref) base = i->second; std::string d = n[0] == '/' ? n.substr(1) : base.substr(0, base.rfind('/') == std::string::npos ? 0 : base.rfind('/') + 1) + n, p; std::vector<std::string> o; size_t i = 0; while (i <= d.size()) { size_t j = d.find('/', i); if (j == std::string::npos) j = d.size(); std::string k = d.substr(i, j - i); if (k == "..") { if (!o.empty()) o.pop_back(); } else if (!k.empty() && k != ".") o.push_back(k); i = j + 1; } for (auto& k : o) p += (p.empty() ? "" : "/") + k;
        if (auto it = t->cache.find(p); it != t->cache.end()) return it->second.Get(t->iso); std::string src; if (!t->mods(p, src)) { t->iso->ThrowException(Exception::Error(t->s("no se encontró el módulo '" + p + "'"))); return {}; } return t->compile(src, p);
    }
};
std::unique_ptr<JsEngine> makeV8(JsNative f, JsModuleLoader m) { return std::make_unique<V8Js>(std::move(f), std::move(m)); }
}  // namespace w2n
#endif
