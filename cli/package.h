#pragma once
#include "../core/engine.h"
namespace w2n {
bool newProject(const std::string& dir, bool react, std::string& err);
bool packageApp(Platform p, const Manifest& m, const std::string& pack, const std::string& out, const std::string& self, std::string& where, std::string& err, const class AotCompiler* aot);
}
