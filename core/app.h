// Web2Native — arranque común de todos los backends.
#pragma once
#include "engine.h"
namespace w2n {
struct AppConfig { std::shared_ptr<Resources> res; Manifest manifest; std::string page; bool dev = false; };
// path: carpeta, archivo .html o .w2n. jsOverride: "" conserva el motor del manifiesto.
bool openApp(const std::string& path, const std::string& jsOverride, AppConfig& out, std::string& err);
bool openAppMemory(Blob data, AppConfig& out, std::string& err);
Env platformEnv(Platform p);              // valores de cada sistema; el backend ajusta tamaño, escala y modo oscuro
int runNativeApp(AppConfig cfg);  // la implementa el backend; bloquea hasta cerrar la última ventana
}  // namespace w2n
