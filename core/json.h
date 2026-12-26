// Web2Native — JSON mínimo para el manifiesto y las opciones de las API nativas.
#pragma once
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>
namespace w2n {
struct Json {
    enum K { Null, Bool, Num, Str, Arr, Obj } k = Null; bool b = false; double n = 0; std::string s; std::vector<Json> a; std::map<std::string, Json> o;
    const Json& operator[](const std::string& key) const { static Json z; auto it = o.find(key); return it == o.end() ? z : it->second; }
    std::string str(const std::string& d = "") const { return k == Str ? s : d; } double num(double d = 0) const { return k == Num ? n : d; } bool boolean(bool d = false) const { return k == Bool ? b : d; }
    static bool parse(std::string_view t, Json& out) { const char *p = t.data(), *e = p + t.size(); if (!val(p, e, out, 0)) return false; ws(p, e); return p == e; }
    static std::string quote(std::string_view v) { std::string r = "\""; for (unsigned char c : v) { if (c == '"' || c == '\\') { r += '\\'; r += (char)c; } else if (c == '\n') r += "\\n"; else if (c == '\r') r += "\\r"; else if (c == '\t') r += "\\t"; else if (c < 32) { char b[8]; snprintf(b, 8, "\\u%04x", c); r += b; } else r += (char)c; } return r + "\""; }
private:
    static void ws(const char*& p, const char* e) { while (p < e && (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r')) p++; }
    static bool strv(const char*& p, const char* e, std::string& r) {
        if (p >= e || *p != '"') return false; p++;
        while (p < e && *p != '"') { if (*p != '\\') { r += *p++; continue; } if (++p >= e) return false; char c = *p++;
            switch (c) { case 'n': r += '\n'; break; case 't': r += '\t'; break; case 'r': r += '\r'; break; case 'b': r += '\b'; break; case 'f': r += '\f'; break;
                case 'u': { auto hx = [&](unsigned& v) { if (e - p < 4) return false; v = (unsigned)strtoul(std::string(p, 4).c_str(), nullptr, 16); p += 4; return true; }; unsigned u, l; if (!hx(u)) return false; if (u >= 0xD800 && u < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') { p += 2; if (!hx(l)) return false; u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); }
                    if (u < 0x80) r += (char)u; else if (u < 0x800) { r += char(0xC0 | u >> 6); r += char(0x80 | (u & 63)); } else if (u < 0x10000) { r += char(0xE0 | u >> 12); r += char(0x80 | (u >> 6 & 63)); r += char(0x80 | (u & 63)); } else { r += char(0xF0 | u >> 18); r += char(0x80 | (u >> 12 & 63)); r += char(0x80 | (u >> 6 & 63)); r += char(0x80 | (u & 63)); } break; }
                default: r += c; } }
        if (p >= e) return false; p++; return true;
    }
    static bool val(const char*& p, const char* e, Json& j, int d) {
        ws(p, e); if (p >= e || d > 64) return false; auto lit = [&](const char* w) { size_t n = std::string_view(w).size(); if ((size_t)(e - p) < n || std::string_view(p, n) != w) return false; p += n; return true; };
        if (*p == '{') { p++; j.k = Obj; ws(p, e); if (p < e && *p == '}') { p++; return true; } for (;;) { std::string key; ws(p, e); if (!strv(p, e, key)) return false; ws(p, e); if (p >= e || *p++ != ':') return false; if (!val(p, e, j.o[key], d + 1)) return false; ws(p, e); if (p >= e) return false; if (*p == ',') { p++; continue; } return *p++ == '}'; } }
        if (*p == '[') { p++; j.k = Arr; ws(p, e); if (p < e && *p == ']') { p++; return true; } for (;;) { j.a.emplace_back(); if (!val(p, e, j.a.back(), d + 1)) return false; ws(p, e); if (p >= e) return false; if (*p == ',') { p++; continue; } return *p++ == ']'; } }
        if (*p == '"') { j.k = Str; return strv(p, e, j.s); }
        if (lit("true")) { j.k = Bool; j.b = true; return true; } if (lit("false")) { j.k = Bool; return true; } if (lit("null")) return true;
        std::string t; while (p < e && (isdigit((unsigned char)*p) || *p == '-' || *p == '+' || *p == '.' || *p == 'e' || *p == 'E')) t += *p++; if (t.empty()) return false; char* q; j.k = Num; j.n = strtod(t.c_str(), &q); return *q == 0;
    }
};
}  // namespace w2n
