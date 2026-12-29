// Web2Native — ruta de este ejecutable y del .w2n que lo acompaña en una app empaquetada.
#pragma once
#include <filesystem>
#include <string>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#ifdef _WIN32
#include <windows.h>
#endif
inline std::string selfPath() {
#if defined(__APPLE__)
    char b[4096]; uint32_t n = sizeof b; return _NSGetExecutablePath(b, &n) ? "" : std::filesystem::weakly_canonical(b).string();
#elif defined(_WIN32)
    wchar_t b[4096]; GetModuleFileNameW(nullptr, b, 4096); return std::filesystem::path(b).string();
#else
    std::error_code ec; return std::filesystem::read_symlink("/proc/self/exe", ec).string();
#endif
}
inline std::string ownPack() {
    std::filesystem::path d = std::filesystem::path(selfPath()).parent_path(); std::error_code ec; for (auto c : {d / "../Resources/app.w2n", d / "app.w2n"}) if (std::filesystem::exists(c, ec)) return c.string(); return "";
}
