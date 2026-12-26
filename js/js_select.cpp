// Web2Native — selección del motor de JS.
#include "../core/js.h"
namespace w2n {
std::unique_ptr<JsEngine> makeJsEngine(const std::string& name, JsNative fn, JsModuleLoader m) {
    std::string n = name;
#if defined(__APPLE__)
    if (n == "system") n = "jsc";
#elif defined(__ANDROID__) || defined(_WIN32)
    if (n == "system") n = "v8";
#endif
    if (n.empty() || n == "quickjs") return makeQuickJs(std::move(fn), std::move(m));
#ifdef W2N_WITH_JSC
    if (n == "jsc") return makeJsc(std::move(fn), std::move(m));
#endif
#ifdef W2N_WITH_V8
    if (n == "v8") return makeV8(std::move(fn), std::move(m));
#endif
    return nullptr;
}
std::string jsEnginesAvailable() {
    std::string s = "quickjs";
#ifdef W2N_WITH_JSC
    s += ", jsc";
#endif
#ifdef W2N_WITH_V8
    s += ", v8";
#endif
    return s;
}
}  // namespace w2n
