// Web2Native — compilación anticipada del JavaScript de una app.
#include "aot.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>
#include "../core/js.h"
extern "C" {
#include "../third_party/quickjs/quickjs.h"
}
#include "../js/aot.h"
namespace w2n {
namespace fs = std::filesystem;
static const size_t kFile = 300000;  // tamaño aproximado de cada .c: se compilan en paralelo
// Al compilar un módulo, QuickJS pide los que importa. Aquí basta con uno vacío: los de verdad se enlazan en la app.
static JSModuleDef* emptyModule(JSContext* ctx, const char* name, void*) { return JS_NewCModule(ctx, name, [](JSContext*, JSModuleDef*) { return 0; }); }
AotCompiler::AotCompiler(bool o) : only(o) {
    rt = JS_NewRuntime(); JS_SetMaxStackSize(rt, 4 * 1024 * 1024); JS_SetModuleLoaderFunc(rt, nullptr, emptyModule, nullptr); ctx = JS_NewContext(rt); runtimeJs = true;
    for (auto [src, len, name] : {std::tuple{kCommonJs, kCommonJsLen, "w2n:common"}, {kRuntimeJs, kRuntimeJsLen, "w2n:runtime"}, {kMediaJs, kMediaJsLen, "w2n:media"}}) add('s', name, std::string(src, len), name, nullptr);
    runtimeJs = false;
}
AotCompiler::~AotCompiler() { JS_FreeContext(ctx); JS_FreeRuntime(rt); }
void AotCompiler::emit(void* o, int kind, const char* s, size_t n) {
    auto* c = (AotCompiler*)o; if (kind == JS_AOT_TABLE) { c->units.back().table.assign(s, n); return; }
    auto& v = kind == JS_AOT_SMALL ? c->small : c->fast; if (v.empty() || v.back().size() + n > kFile) v.push_back(std::string(kind == JS_AOT_SMALL ? "#define AOT_SMALL\n" : "") + "#define W2N_AOT\n#define W2N_AOT_DEFS\n#include \"quickjs.c\"\n#include \"aot/aot_rt.h\"\n"); v.back().append(s, n);
}
void AotCompiler::dynamic(void* o, const char* what, const char* file, int line, int) { auto* c = (AotCompiler*)o; if (!c->runtimeJs) c->problems.push_back(std::string(file) + ":" + std::to_string(line) + ": " + what); }
bool AotCompiler::add(char kind, const std::string& seen, const std::string& src, const std::string& name, std::string* syntax) {
    std::string key = aotKey(kind, seen); if (keys.count(key)) return true;
    JSValue v = JS_Eval(ctx, src.c_str(), src.size(), name.c_str(), (kind == 'm' ? JS_EVAL_TYPE_MODULE : JS_EVAL_TYPE_GLOBAL) | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(v)) { JSValue e = JS_GetException(ctx); if (syntax) { const char* s = JS_ToCString(ctx, e); JSValue st = JS_GetPropertyStr(ctx, e, "stack"); const char* t = JS_ToCString(ctx, st); *syntax = name + ": " + (s ? s : "error") + (t && *t ? std::string(" ") + t : ""); while (!syntax->empty() && syntax->back() == '\n') syntax->pop_back(); JS_FreeCString(ctx, s); JS_FreeCString(ctx, t); JS_FreeValue(ctx, st); } JS_FreeValue(ctx, e); return false; }
    size_t n = 0, m = 0; uint8_t* full = JS_WriteObject(ctx, &n, v, JS_WRITE_OBJ_BYTECODE); uint8_t* code = JS_WriteObject(ctx, &m, v, JS_WRITE_OBJ_BYTECODE | JS_WRITE_OBJ_STRIP_SOURCE); JS_FreeValue(ctx, v);
    bool ok = full && code; if (ok) {
        std::string prefix = "u" + std::to_string(units.size()) + "_"; units.push_back({key, std::string((char*)code, m), "", 0}); JSAotOptions o{}; o.prefix = prefix.c_str(); if (!only && !runtimeJs) { o.source = src.c_str(); o.source_len = src.size(); } o.write = emit; o.dynamic = dynamic; o.opaque = this;
        int k = js_aot_generate(ctx, full, n, &o); if (k < 0) { ok = false; units.back() = {"", "", "static const JSAotEntry " + prefix + "table[]={{0,0,0,0}};\n", 0}; if (syntax) *syntax = name + ": no se pudo generar el código"; } else { units.back().count = k; functions += k; for (size_t p = 0; (p = units.back().table.find("{" + prefix, p)) != std::string::npos; p++) native++; keys.insert(key); }
    }
    js_free(ctx, full); js_free(ctx, code); return ok;
}
// Con --js-aot-only, el paquete lleva esta marca en vez del texto.
std::string AotCompiler::stub(const std::string& s) const { return only ? "/*w2n-aot " + aotKey('t', s) + "*/" : s; }
// Un worker creado desde un Blob es JavaScript dinámico, pero no se puede saber con seguridad sin ejecutar la app: solo se avisa.
void AotCompiler::failed(const std::string& e) { if (only) problems.push_back(e); else warnings.push_back("queda para el intérprete: " + e); }
void AotCompiler::blobs(const std::string& name, const std::string& s) { auto has = [&](const char* k) { return s.find(k) != std::string::npos; }; if (only && has("createObjectURL") && (has("new Worker") || has("addModule"))) warnings.push_back(name + ": un Worker o AudioWorklet creado desde un Blob no funciona con --js-aot-only"); }
std::string AotCompiler::inlineScript(const std::string& page, int i, bool module, const std::string& text) {
    std::string e, r = stub(text); blobs(page, text); if (!add(module ? 'm' : 's', r, text, page + "#script" + std::to_string(i), &e)) failed(e); return r;
}
void AotCompiler::scriptTag(const std::string& f, bool module) { tags[f] |= module ? 2 : 1; }
void AotCompiler::handler(const std::string& page, const std::string& t) { std::string e; if (!add('f', "event\n" + t, aotFunction("event", t), page, &e)) failed(e); }
void AotCompiler::link(const std::string& page, const std::string& href) { std::string h; for (char c : href) if ((unsigned char)c > 32) h += (char)tolower(c); if (h.rfind("javascript:", 0) == 0) problems.push_back(page + ": enlace javascript:"); }
std::string AotCompiler::file(const std::string& name, const std::string& text) {
    std::string x = fs::path(name).extension().string(); for (char& c : x) c = (char)tolower(c); if (x != ".js" && x != ".mjs" && x != ".cjs") return text; files[name] = text; return stub(text);
}
// Los módulos de AudioWorklet se evalúan sin "export" y dos veces: ver AudioWorklet en js/media.js.
void AotCompiler::worklet(const std::string& name, const std::string& text) {
    if (text.find("registerProcessor") == std::string::npos) return; std::string s;
    { JSValue g = JS_GetGlobalObject(ctx), a = JS_NewStringLen(ctx, text.data(), text.size()); JS_SetPropertyStr(ctx, g, "__src", a); static const char k[] = "__src.replace(/^\\s*export\\s+(default\\s+)?/gm, \"\")"; JSValue r = JS_Eval(ctx, k, sizeof k - 1, "", 0); size_t n; const char* t = JS_ToCStringLen(ctx, &n, r); if (t) s.assign(t, n); JS_FreeCString(ctx, t); JS_FreeValue(ctx, r); JS_FreeValue(ctx, g); }
    static const std::string params = "registerProcessor,AudioWorkletProcessor,sampleRate,currentTime,currentFrame,globalThis,self"; std::string seen = only ? stub(text) : s; add('f', params + "\n" + seen, aotFunction(params, s), name, nullptr); add('s', seen, s, name, nullptr);
}
bool AotCompiler::finish(std::string& err) {
    for (auto& [name, text] : files) {
        blobs(name, text);
        // Sin etiqueta <script>: puede ser un módulo importado, un worker o un worklet. Se compila de las dos formas posibles.
        int t = tags.count(name) ? tags[name] : 3; std::string seen = stub(text), e1, e2; bool a = (t & 1) && add('s', seen, text, name, &e1); if (a && t == 3) { auto old = problems; add('m', seen, text, name, &e2); problems = old; } else if (!a) a = (t & 2) && add('m', seen, text, name, &e2);
        if (!a) failed(e2.empty() ? e1 : e2); if (t == 3) { auto old = problems; worklet(name, text); problems = old; }
    }
    files.clear(); if (!only || problems.empty()) return true;
    std::vector<std::string> u; for (auto& p : problems) if (std::find(u.begin(), u.end(), p) == u.end()) u.push_back(p);
    err = "--js-aot-only no permite JavaScript que se compila al ejecutarse (eval, new Function, setTimeout con texto, enlaces javascript:):"; for (size_t i = 0; i < u.size() && i < 20; i++) err += "\n  " + u[i]; if (u.size() > 20) err += "\n  y " + std::to_string(u.size() - 20) + " más"; return false;
}
bool AotCompiler::write(const std::string& dir, std::string& err) const {
    std::error_code ec; fs::create_directories(dir, ec); std::set<std::string> names;
    // El make de macOS (3.81) compara fechas por segundos: si un .c cambia en el mismo segundo en que se compiló, usa el objeto viejo. Se espera al segundo siguiente antes de la primera escritura.
    bool wait = fs::exists(fs::path(dir) / "aot_units.c", ec);
    auto put = [&](const std::string& n, const std::string& s) { names.insert(n); fs::path p = fs::path(dir) / n; { std::ifstream f(p, std::ios::binary); if (f && std::string((std::istreambuf_iterator<char>(f)), {}) == s) return true; } if (wait) { std::this_thread::sleep_for(std::chrono::milliseconds(1100)); wait = false; } std::ofstream f(p, std::ios::binary); f << s; f.close(); if (!f) err = "no se pudo escribir " + p.string(); return bool(f); };
    for (size_t i = 0; i < fast.size(); i++) if (!put("aot_f" + std::to_string(i) + ".c", fast[i])) return false; for (size_t i = 0; i < small.size(); i++) if (!put("aot_s" + std::to_string(i) + ".c", small[i])) return false;
    std::string t = "#include \"js/aot.h\"\n", l;
    for (size_t i = 0; i < units.size(); i++) {
        auto& u = units[i]; std::string n = std::to_string(i); t += u.table + "static const uint64_t c" + n + "[]={"; char b[32]; for (size_t k = 0; k < u.code.size(); k += 8) { uint64_t w = 0; for (size_t j = 0; j < 8 && k + j < u.code.size(); j++) w |= (uint64_t)(unsigned char)u.code[k + j] << (8 * j); snprintf(b, sizeof b, "0x%llxu,", (unsigned long long)w); t += b; if (k % 64 == 56) t += "\n"; } t += "};\n";
        l += "{\"" + u.key + "\",c" + n + "," + std::to_string(u.code.size()) + ",u" + n + "_table," + std::to_string(u.count) + "},\n";
    }
    t += "const W2nAotUnit w2n_aot_units[]={\n" + l + "};\nconst unsigned w2n_aot_count=" + std::to_string(units.size()) + ";\n"; if (!put("aot_units.c", t)) return false;
    if (!put("aot.cmake", std::string("# Generado por w2n package.\nset(W2N_AOT_FILES_STAMP \"" W2N_AOT_STAMP "\")\nset(W2N_JS_AOT_ONLY ") + (only ? "ON" : "OFF") + ")\n")) return false;
    for (auto& e : fs::directory_iterator(dir, ec)) { std::string n = e.path().filename().string(); if (n.rfind("aot_", 0) == 0 && e.path().extension() == ".c" && !names.count(n)) fs::remove(e.path(), ec); } return true;
}
}  // namespace w2n
