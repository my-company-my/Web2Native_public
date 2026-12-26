// Web2Native — formato binario .w2n: DOM plano, reglas analizadas, estilos iniciales resueltos y recursos.
#pragma once
#include "engine.h"

namespace w2n {
struct Pack {
    Blob mem; std::string manifest;
    struct Asset { size_t off, size; }; std::unordered_map<std::string, Asset> assets;
    struct Page { size_t off, size; }; std::unordered_map<std::string, Page> pages;
    std::vector<std::string_view> strings; uint8_t platform = 0;
    bool open(Blob b, std::string& err);
    bool hasPage(const std::string& p) const { return pages.count(p) != 0; }
    // Reconstruye el DOM y las hojas sin analizar texto. Devuelve true si los estilos precalculados son válidos en este entorno.
    bool loadPage(const std::string& p, Engine& e) const;
    struct Stats { size_t pages = 0, nodes = 0, styles = 0, rules = 0, dropped = 0, assets = 0, bytes = 0, source = 0; };
    static bool build(const std::vector<std::string>& dirs, const std::set<std::string>& skip, const Manifest& man, const std::string& manifestJson, const Env& env, std::string& out, Stats& st, std::vector<std::string>& warnings, std::string& err);
};
}  // namespace w2n
