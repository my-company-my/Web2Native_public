// Web2Native — base SQLite de cada app.
#include "store.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include "../third_party/sqlite/sqlite3.h"
namespace w2n {
namespace fs = std::filesystem;
static const char* kSchema = R"(
CREATE TABLE IF NOT EXISTS ls(k TEXT PRIMARY KEY, v TEXT) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS dbs(id INTEGER PRIMARY KEY, name TEXT UNIQUE, v REAL);
CREATE TABLE IF NOT EXISTS stores(id INTEGER PRIMARY KEY AUTOINCREMENT, db INTEGER, name TEXT, path TEXT, auto INTEGER, next REAL, UNIQUE(db, name));
CREATE TABLE IF NOT EXISTS idx(id INTEGER PRIMARY KEY AUTOINCREMENT, store INTEGER, name TEXT, path TEXT, uniq INTEGER, multi INTEGER, UNIQUE(store, name));
CREATE TABLE IF NOT EXISTS rec(id INTEGER PRIMARY KEY, store INTEGER, k BLOB, v BLOB, UNIQUE(store, k));
CREATE TABLE IF NOT EXISTS ent(idx INTEGER, k BLOB, pk BLOB, PRIMARY KEY(idx, k, pk)) WITHOUT ROWID;
CREATE INDEX IF NOT EXISTS ent_pk ON ent(idx, pk);
CREATE TABLE IF NOT EXISTS cch(id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT UNIQUE);
CREATE TABLE IF NOT EXISTS cent(id INTEGER PRIMARY KEY AUTOINCREMENT, cache INTEGER, url TEXT, method TEXT, req TEXT, status INTEGER, st TEXT, h TEXT, body BLOB);
CREATE INDEX IF NOT EXISTS cent_url ON cent(cache, url);
)";
// El SQL lo escribe el motor, pero la página comparte el proceso: no se permite abrir otros archivos.
static int guard(void*, int a, const char*, const char*, const char*, const char*) { return a == SQLITE_ATTACH || a == SQLITE_DETACH || a == SQLITE_PRAGMA ? SQLITE_DENY : SQLITE_OK; }
std::shared_ptr<Store> Store::open(const std::string& dir, std::string& err) {
    fs::path d(std::u8string(dir.begin(), dir.end())); std::error_code ec; fs::create_directories(d, ec); auto s = std::make_shared<Store>(); auto u = (d / "web.sqlite3").u8string(); s->file_.assign(u.begin(), u.end());
    if (sqlite3_open_v2(s->file_.c_str(), &s->db_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK) { err = sqlite3_errmsg(s->db_); return nullptr; } sqlite3_busy_timeout(s->db_, 3000); char* e = nullptr;
    if (sqlite3_exec(s->db_, "PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA temp_store=MEMORY;", nullptr, nullptr, &e) != SQLITE_OK || sqlite3_exec(s->db_, kSchema, nullptr, nullptr, &e) != SQLITE_OK) { err = e ? e : "SQLite"; sqlite3_free(e); return nullptr; }
    fs::path old = d / "localStorage.bin"; if (fs::exists(old, ec)) {  // datos de la versión 1.1: textos precedidos de su longitud
        { std::ifstream f(old, std::ios::binary); std::string b((std::istreambuf_iterator<char>(f)), {}), k, v; const char *p = b.data(), *end = p + b.size(); auto rd = [&](std::string& o) { uint32_t n; if (end - p < 4) return false; memcpy(&n, p, 4); p += 4; if ((size_t)(end - p) < n) return false; o.assign(p, n); p += n; return true; }; s->run("BEGIN IMMEDIATE", {}, 0, false); while (rd(k) && rd(v)) s->run("INSERT OR IGNORE INTO ls VALUES(?,?)", {k, v}, 0, false); s->run("COMMIT", {}, 0, false); } fs::remove(old, ec); }
    sqlite3_busy_timeout(s->db_, 0); sqlite3_set_authorizer(s->db_, guard, nullptr); return s;
}
Store::~Store() { for (auto& s : st_) sqlite3_finalize(s.second); sqlite3_close_v2(db_); }
double Store::size() const { std::error_code ec; double n = 0; for (const char* x : {"", "-wal"}) { std::string f = file_ + x; auto s = fs::file_size(fs::path(std::u8string(f.begin(), f.end())), ec); if (!ec) n += (double)s; } return n; }
JsVal Store::run(const std::string& sql, const std::vector<JsVal>& a, size_t first, bool rows) {
    auto fail = [&](int rc) { std::string m = std::string(rc == SQLITE_BUSY || rc == SQLITE_LOCKED ? "BUSY " : rc == SQLITE_CONSTRAINT ? "CONSTRAINT " : rc == SQLITE_FULL ? "FULL " : "") + sqlite3_errmsg(db_); throw std::runtime_error(m); }; auto it = st_.find(sql); if (it == st_.end()) { sqlite3_stmt* s = nullptr; if (int rc = sqlite3_prepare_v3(db_, sql.data(), (int)sql.size(), SQLITE_PREPARE_PERSISTENT, &s, nullptr); rc != SQLITE_OK) fail(rc); it = st_.emplace(sql, s).first; }
    sqlite3_stmt* s = it->second; struct Reset { sqlite3_stmt* s; ~Reset() { sqlite3_reset(s); sqlite3_clear_bindings(s); } } rs{s}; int n = sqlite3_bind_parameter_count(s); for (int i = 0; i < n && first + i < a.size(); i++) { const JsVal& v = a[first + i]; if (auto* d = std::get_if<double>(&v)) { if (*d == (double)(int64_t)*d && std::abs(*d) < 9e15) sqlite3_bind_int64(s, i + 1, (int64_t)*d); else sqlite3_bind_double(s, i + 1, *d); } else if (auto* b = std::get_if<bool>(&v)) sqlite3_bind_int(s, i + 1, *b); else if (auto* t = std::get_if<std::string>(&v)) sqlite3_bind_text(s, i + 1, t->data(), (int)t->size(), SQLITE_STATIC); else if (auto* y = std::get_if<Bytes>(&v)) sqlite3_bind_blob(s, i + 1, y->size ? (const void*)y->data : "", (int)y->size, SQLITE_STATIC); }
    auto cell = [&](int c) -> JsVal { switch (sqlite3_column_type(s, c)) { case SQLITE_INTEGER: case SQLITE_FLOAT: return sqlite3_column_double(s, c); case SQLITE_TEXT: return std::string((const char*)sqlite3_column_text(s, c), sqlite3_column_bytes(s, c)); case SQLITE_BLOB: return Bytes(std::string((const char*)sqlite3_column_blob(s, c), sqlite3_column_bytes(s, c))); default: return {}; } };
    int rc = sqlite3_step(s); if (rc != SQLITE_ROW && rc != SQLITE_DONE) fail(rc); int nc = sqlite3_column_count(s); if (!rows) { if (rc == SQLITE_DONE) return {}; return cell(0); }
    std::string o; auto u32 = [&](uint32_t v) { o.append((char*)&v, 4); }; u32((uint32_t)nc); while (rc == SQLITE_ROW) { for (int c = 0; c < nc; c++) { int t = sqlite3_column_type(s, c); o += (char)t; if (t == SQLITE_INTEGER || t == SQLITE_FLOAT) { double d = sqlite3_column_double(s, c); o.append((char*)&d, 8); } else if (t == SQLITE_TEXT || t == SQLITE_BLOB) { const void* p = t == SQLITE_TEXT ? (const void*)sqlite3_column_text(s, c) : sqlite3_column_blob(s, c); int k = sqlite3_column_bytes(s, c); u32((uint32_t)k); if (k) o.append((const char*)p, k); } } rc = sqlite3_step(s); } if (rc != SQLITE_DONE) fail(rc); return Bytes(std::move(o));
}
}  // namespace w2n
