// Web2Native — apertura de una app desde carpeta, .html o .w2n.
#include "app.h"
#include <filesystem>
#include "pack.h"
namespace w2n {
Env platformEnv(Platform p) {
    Env e; e.platform = p; switch (p) { case Platform::MacOS: e.width = 900; e.height = 640; e.scale = 2; e.systemFontSize = 13; e.pageMargin = 20; e.paragraphSpacing = .75f; break; case Platform::IOS: e.width = 393; e.height = 852; e.scale = 3; e.systemFontSize = 17; e.pageMargin = 16; e.paragraphSpacing = .6f; e.touch = true; break;
        case Platform::Android: e.width = 412; e.height = 915; e.scale = 2.625f; e.systemFontSize = 16; e.pageMargin = 16; e.paragraphSpacing = .75f; e.touch = true; break; case Platform::Windows: e.width = 900; e.height = 640; e.scale = 1; e.systemFontSize = 14; e.pageMargin = 24; e.paragraphSpacing = .85f; break; default: break; } return e;
}
struct PackRes : Resources {
    Pack pk; const Pack* pack() const override { return &pk; }
    bool read(const std::string& p, Blob& b) override { auto it = pk.assets.find(p); if (it == pk.assets.end()) return false; b.data = pk.mem.data + it->second.off; b.size = it->second.size; b.owner = pk.mem.owner; return true; }  // sin copia
};
std::shared_ptr<Resources> openPackMemory(Blob b, std::string& err) { auto r = std::make_shared<PackRes>(); return r->pk.open(b, err) ? r : nullptr; }
bool openAppMemory(Blob data, AppConfig& c, std::string& err) { c.res = openPackMemory(data, err); return c.res && c.manifest.parse(c.res->pack()->manifest, err) && (c.page = c.manifest.main, true); }
bool openApp(const std::string& path, const std::string& js, AppConfig& c, std::string& err) {
    namespace fs = std::filesystem; fs::path p(std::u8string(path.begin(), path.end())); std::error_code ec; auto u8 = [](const fs::path& q) { auto s = q.u8string(); return std::string(s.begin(), s.end()); };
    if (fs::is_directory(p, ec)) { c.res = openDir(path); c.dev = true; }
    else if (fs::is_regular_file(p, ec)) { if (p.extension() == ".w2n") { c.res = openPack(path, err); if (!c.res) return false; } else { fs::path d = fs::absolute(p).parent_path(); c.res = openDir(u8(d)); c.page = u8(p.filename()); c.dev = true; } }
    else { err = "no existe: " + path; return false; }
    if (auto* pk = c.res->pack()) { if (!c.manifest.parse(pk->manifest, err)) return false; } else { bool ok; std::string j = c.res->text("w2n.json", &ok); if (ok && !c.manifest.parse(j, err)) return false; }
    if (c.page.empty()) c.page = c.manifest.main; if (!js.empty()) c.manifest.js = js; return true;
}
}  // namespace w2n
