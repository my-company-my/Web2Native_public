// Web2Native — sistema de build para React (JSX), TypeScript y paquetes npm. Usa esbuild y, si el proyecto lo pide, Tailwind CSS.
#pragma once
#include "../core/app.h"
namespace w2n {
struct Bundle {
    std::string root, out; std::vector<std::string> inputs, dirs; bool prod = false, yes = false; std::string size;
    // true si la app tiene JSX, TypeScript o módulos npm que un motor de JS no puede leer.
    static bool needed(const std::string& root, const AppConfig& cfg);
    bool build(AppConfig& cfg, std::string& err);  // compila, y cambia cfg.res y cfg.page
};
// Lee primero de las carpetas del principio.
std::shared_ptr<Resources> openDirs(const std::vector<std::string>& dirs);
// Vigila la carpeta: cuando un archivo cambia llama a rebuild y recarga las ventanas.
std::shared_ptr<Resources> watchDir(std::shared_ptr<Resources> r, const std::string& root, std::function<bool()> rebuild);
}  // namespace w2n
