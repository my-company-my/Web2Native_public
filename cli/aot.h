// Web2Native — compilación anticipada del JavaScript de una app: texto -> bytecode de QuickJS -> C (third_party/quickjs/aot).
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "../core/pack.h"
struct JSContext; struct JSRuntime;
namespace w2n {
class AotCompiler : public ScriptSink {
public:
    explicit AotCompiler(bool only);  // only: --js-aot-only
    ~AotCompiler() override;
    std::string inlineScript(const std::string& page, int index, bool module, const std::string& text) override;
    void scriptTag(const std::string& file, bool module) override;
    void handler(const std::string& page, const std::string& text) override;
    void link(const std::string& page, const std::string& href) override;
    std::string file(const std::string& name, const std::string& text) override;
    // Compila lo que falta. false: hay JavaScript dinámico o con errores (solo con only).
    bool finish(std::string& err);
    // Escribe los .c y aot.cmake en dir. Conserva los que no cambian, para no compilarlos otra vez.
    bool write(const std::string& dir, std::string& err) const;
    bool exclusive() const { return only; }
    std::vector<std::string> warnings;
    int functions = 0, native = 0; size_t scripts() const { return units.size(); }
private:
    struct Unit { std::string key, code, table; int count; };
    bool only; JSRuntime* rt; JSContext* ctx; std::vector<Unit> units; std::set<std::string> keys; std::vector<std::string> problems;
    std::map<std::string, int> tags; std::map<std::string, std::string> files; std::vector<std::string> fast, small;  // cada elemento es un archivo .c
    // seen: el texto que verá el motor. src: el que se compila.
    bool add(char kind, const std::string& seen, const std::string& src, const std::string& name, std::string* syntax);
    std::string stub(const std::string& text) const; void failed(const std::string& error); void worklet(const std::string& name, const std::string& text); void blobs(const std::string& name, const std::string& text);
    static void emit(void* self, int kind, const char* s, size_t n); static void dynamic(void* self, const char* what, const char* file, int line, int col); bool runtimeJs = false;
};
}  // namespace w2n
