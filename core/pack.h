// Web2Native — formato binario .w2n: DOM plano, reglas analizadas, estilos iniciales resueltos y recursos.
#pragma once
#include "engine.h"

namespace w2n {
// Recibe el JavaScript de la app mientras se crea el paquete. Devuelve el texto que se guarda.
struct ScriptSink {
    virtual ~ScriptSink() = default;
    virtual std::string inlineScript(const std::string& page, int index, bool module, const std::string& text) = 0;
    virtual void scriptTag(const std::string& file, bool module) = 0;                 // <script src>
    virtual void handler(const std::string& page, const std::string& text) = 0;      // onclick="…"
    virtual void link(const std::string& page, const std::string& href) = 0;
    virtual std::string file(const std::string& name, const std::string& text) = 0;  // todos los recursos
};
struct Pack {
    Blob mem; std::string manifest;
    struct Asset { size_t off, size; }; std::unordered_map<std::string, Asset> assets;
    struct Page { size_t off, size; }; std::unordered_map<std::string, Page> pages;
    std::vector<std::string_view> strings; uint8_t platform = 0;
    bool open(Blob b, std::string& err);
    bool hasPage(const std::string& p) const { return pages.count(p) != 0; }
    // Reconstruye el DOM y las hojas sin analizar texto. Devuelve true si los estilos precalculados son válidos en este entorno.
    bool loadPage(const std::string& p, Engine& e) const;
    struct Stats { size_t pages = 0, nodes = 0, styles = 0, rules = 0, dropped = 0, assets = 0, bytes = 0, source = 0, code = 0; };
    static bool build(const std::vector<std::string>& dirs, const std::set<std::string>& skip, const Manifest& man, const std::string& manifestJson, const Env& env, std::string& out, Stats& st, std::vector<std::string>& warnings, std::string& err, ScriptSink* js = nullptr);
};
}  // namespace w2n
