#pragma once
#include "../core/engine.h"
namespace w2n {
struct ExportResult { std::string text, defaultName, error; std::vector<std::pair<std::string, std::string>> extra; std::vector<std::string> lost; };
ExportResult exportPage(Engine& e, const std::string& format, const Manifest& m);
}
