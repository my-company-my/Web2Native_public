// Web2Native — base SQLite de cada app: IndexedDB, Cache y localStorage. Una conexión por motor de JS (ventana o worker).
#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "js.h"
struct sqlite3; struct sqlite3_stmt;
namespace w2n {
class Store {
public:
    static std::shared_ptr<Store> open(const std::string& dir, std::string& err); ~Store();
    // Parámetros: número, texto, Bytes o vacío (NULL). Sin filas: vacío. Una celda: su valor. En otro caso, Bytes con todas las filas (formato en js/common.js, unrow).
    // Lanza runtime_error; el mensaje empieza con "BUSY" si otra conexión escribe.
    JsVal run(const std::string& sql, const std::vector<JsVal>& args, size_t first, bool rows); double size() const;
private:
    sqlite3* db_ = nullptr; std::string file_; std::unordered_map<std::string, sqlite3_stmt*> st_;
};
}  // namespace w2n
