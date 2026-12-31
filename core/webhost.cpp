// Web2Native — operaciones comunes: texto, base64, compresión, blobs, almacén de registros y workers.
#include "webhost.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <queue>
#include <random>
#include <thread>
#ifndef _WIN32
#include <pthread.h>
#else
#include <windows.h>
#endif
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif
namespace w2n {
namespace fs = std::filesystem;
static fs::path u8p(const std::string& s) { return fs::path((const char8_t*)s.c_str()); }
double monotonicMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static std::mutex langM; static std::string langSet;
void setSystemLanguage(std::string t) { std::lock_guard<std::mutex> l(langM); langSet = std::move(t); }
std::string systemLanguage() {
    { std::lock_guard<std::mutex> l(langM); if (!langSet.empty()) return langSet; } std::string s;
#if defined(_WIN32)
    ULONG n = 0, z = 0; if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &n, nullptr, &z) && z > 1) { std::wstring w(z, 0); if (GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &n, w.data(), &z)) for (wchar_t c : w) { if (!c) break; s += (char)c; } }  // lista separada por ceros: la primera es la preferida
#elif defined(__APPLE__)
    if (CFArrayRef a = CFLocaleCopyPreferredLanguages()) { char b[64]; if (CFArrayGetCount(a) && CFStringGetCString((CFStringRef)CFArrayGetValueAtIndex(a, 0), b, sizeof b, kCFStringEncodingUTF8)) s = b; CFRelease(a); }
#else
    for (const char* v : {"LC_ALL", "LC_MESSAGES", "LANG"}) if (const char* l = getenv(v); l && *l) { s = l; break; } s = s.substr(0, s.find_first_of(".@")); std::replace(s.begin(), s.end(), '_', '-');
#endif
    return s.empty() || s == "C" || s == "POSIX" ? "en-US" : s;  // sin idioma configurado, el mismo valor que Chromium
}
std::string sanitizeUtf8(const uint8_t* p, size_t n, bool* ok) {
    std::string o; o.reserve(n); size_t i = 0; if (ok) *ok = true;
    while (i < n) {
        uint8_t c = p[i]; if (c < 0x80) { size_t j = i; while (j < n && p[j] < 0x80) j++; o.append((const char*)p + i, j - i); i = j; continue; }
        int len = c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0; int k = 1;
        if (len) { uint8_t lo = c == 0xE0 ? 0xA0 : c == 0xF0 ? 0x90 : 0x80, hi = c == 0xED ? 0x9F : c == 0xF4 ? 0x8F : 0xBF; if (i + 1 < n && p[i + 1] >= lo && p[i + 1] <= hi) { k = 2; while (k < len && i + k < n && (p[i + k] & 0xC0) == 0x80) k++; } }
        if (len && k == len) o.append((const char*)p + i, len); else { o += "\xEF\xBF\xBD"; if (ok) *ok = false; } i += k;
    }
    return o;
}
static const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string base64Encode(const uint8_t* p, size_t n) { std::string o; o.reserve(n * 4 / 3 + 4); for (size_t i = 0; i < n; i += 3) { uint32_t v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0); o += B64[v >> 18]; o += B64[v >> 12 & 63]; o += i + 1 < n ? B64[v >> 6 & 63] : '='; o += i + 2 < n ? B64[v & 63] : '='; } return o; }
bool base64Decode(std::string_view s, std::string& o) { static const auto T = [] { std::array<int8_t, 256> t; t.fill(-1); for (int i = 0; i < 64; i++) t[(uint8_t)B64[i]] = (int8_t)i; t['-'] = 62; t['_'] = 63; for (char c : {'=', '\n', '\r', ' ', '\t', '\f'}) t[(uint8_t)c] = -2; return t; }(); o.reserve(s.size() * 3 / 4); uint32_t v = 0; int n = 0; for (char c : s) { int d = T[(uint8_t)c]; if (d == -1) return false; if (d < 0) continue; v = v << 6 | (uint32_t)d; if ((n += 6) >= 8) { n -= 8; o += (char)(v >> n & 255); } } return true; }
// ---------------------------------------------------------------- DEFLATE (RFC 1951), zlib (1950) y gzip (1952)
static uint32_t crc32(const uint8_t* p, size_t n) { static const auto T = [] { std::array<uint32_t, 256> t; for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; t[i] = c; } return t; }(); uint32_t c = ~0u; while (n--) c = T[(c ^ *p++) & 255] ^ c >> 8; return ~c; }
static uint32_t adler(const uint8_t* p, size_t n) { uint32_t a = 1, b = 0; while (n) { size_t k = std::min<size_t>(n, 5552); n -= k; while (k--) { a += *p++; b += a; } a %= 65521; b %= 65521; } return b << 16 | a; }
static const uint16_t LB[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258}, DB[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t LE[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0}, DE[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
struct Huff {  // tabla directa de 10 bits y recorrido canónico para códigos más largos
    uint16_t count[16] = {}, sym[320] = {}; uint16_t fast[1024] = {};
    bool build(const uint8_t* len, int n) { memset(count, 0, sizeof count); memset(fast, 0, sizeof fast); for (int i = 0; i < n; i++) count[len[i]]++; count[0] = 0; int left = 1; for (int i = 1; i < 16; i++) { left = (left << 1) - count[i]; if (left < 0) return false; } uint16_t off[16] = {}; for (int i = 1; i < 15; i++) off[i + 1] = off[i] + count[i]; for (int i = 0; i < n; i++) if (len[i]) sym[off[len[i]]++] = (uint16_t)i;
        uint32_t code = 0, next[16] = {}; for (int i = 1; i < 16; i++) { code = (code + (i > 1 ? count[i - 1] : 0)) << 1; next[i] = code; } for (int i = 0; i < n; i++) if (int l = len[i]) { uint32_t c = next[l]++; if (l > 10) continue; uint32_t r = 0; for (int k = 0; k < l; k++) r |= (c >> k & 1) << (l - 1 - k); for (uint32_t k = r; k < 1024; k += 1u << l) fast[k] = (uint16_t)(l << 12 | i); } return true; }
};
static bool inflateRaw(const uint8_t* p, size_t n, size_t& used, std::string& out) {
    size_t pos = 0; uint64_t bb = 0; int bn = 0; auto fill = [&] { while (bn <= 56 && pos < n) { bb |= (uint64_t)p[pos++] << bn; bn += 8; } }; bool bad = false; auto bits = [&](int k) -> uint32_t { if (bn < k) fill(); if (bn < k) { bad = true; return 0; } uint32_t v = (uint32_t)(bb & ((1ull << k) - 1)); bb >>= k; bn -= k; return v; };
    auto dec = [&](const Huff& h) -> int { if (bn < 15) fill(); uint16_t f = h.fast[bb & 1023]; if (f) { int l = f >> 12; if (l > bn) { bad = true; return -1; } bb >>= l; bn -= l; return f & 0xFFF; } int code = 0, first = 0, idx = 0; for (int l = 1; l < 16; l++) { if (bn < l) break; code |= (int)(bb >> (l - 1) & 1); int c = h.count[l]; if (code - c < first) { bb >>= l; bn -= l; return h.sym[idx + code - first]; } idx += c; first = (first + c) << 1; code <<= 1; } bad = true; return -1; };
    static const auto fixed = [] { std::pair<Huff, Huff> r; uint8_t l[288]; for (int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; r.first.build(l, 288); uint8_t d[30]; memset(d, 5, 30); r.second.build(d, 30); return r; }();
    for (bool last = false; !last && !bad;) {
        last = bits(1); int t = (int)bits(2); if (bad || t == 3) return false;
        if (t == 0) { bits(bn & 7); uint32_t len = bits(16), nl = bits(16); if (bad || (len ^ 0xFFFF) != nl) return false; while (len && bn >= 8) { out += (char)bits(8); len--; } if (n - pos < len) return false; out.append((const char*)p + pos, len); pos += len; continue; }
        Huff hl, hd; const Huff *L = &fixed.first, *D = &fixed.second; if (t == 2) { int nl = (int)bits(5) + 257, nd = (int)bits(5) + 1, nc = (int)bits(4) + 4; uint8_t len[320] = {}; static const uint8_t ord[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15}; for (int i = 0; i < nc; i++) len[ord[i]] = (uint8_t)bits(3); if (bad || nl > 286 || !hl.build(len, 19)) return false; Huff cl = hl; memset(len, 0, sizeof len); for (int i = 0; i < nl + nd;) { int s = dec(cl); if (s < 0) return false; if (s < 16) { len[i++] = (uint8_t)s; continue; } int v = 0, r; if (s == 16) { if (!i) return false; v = len[i - 1]; r = 3 + (int)bits(2); } else r = s == 17 ? 3 + (int)bits(3) : 11 + (int)bits(7); if (bad || i + r > nl + nd) return false; while (r--) len[i++] = (uint8_t)v; } if (!len[256] || !hl.build(len, nl) || !hd.build(len + nl, nd)) return false; L = &hl; D = &hd; }
        for (;;) { int s = dec(*L); if (s < 0) return false; if (s < 256) { out += (char)s; continue; } if (s == 256) break; s -= 257; if (s > 28) return false; size_t len = LB[s] + bits(LE[s]); int d = dec(*D); if (d < 0 || d > 29) return false; size_t dist = DB[d] + bits(DE[d]); if (bad || dist > out.size()) return false; size_t at = out.size() - dist; if (dist >= len) out.append(out.data() + at, len); else for (size_t i = 0; i < len; i++) out += out[at + i]; }
    }
    used = pos - (size_t)(bn / 8); return !bad;
}
bool inflateData(const std::string& f, const uint8_t* p, size_t n, std::string& out) {
    if (f == "deflate-raw") { size_t u; return inflateRaw(p, n, u, out); }
    if (f == "deflate") { if (n < 6 || (p[0] & 15) != 8 || (p[0] << 8 | p[1]) % 31 || p[1] & 32) return false; size_t u; if (!inflateRaw(p + 2, n - 2, u, out) || n - 2 - u < 4) return false; const uint8_t* q = p + 2 + u; return adler((const uint8_t*)out.data(), out.size()) == ((uint32_t)q[0] << 24 | q[1] << 16 | q[2] << 8 | q[3]); }
    size_t i = 0; if (!n) return false; while (i < n) { if (n - i < 18 || p[i] != 0x1f || p[i + 1] != 0x8b || p[i + 2] != 8) return i > 0; int fl = p[i + 3]; i += 10; if (fl & 4) { if (n - i < 2) return false; i += 2 + (p[i] | p[i + 1] << 8); } for (int b : {8, 16}) if (fl & b) { while (i < n && p[i]) i++; i++; } if (fl & 2) i += 2; if (i >= n) return false; std::string o; size_t u; if (!inflateRaw(p + i, n - i, u, o)) return false; i += u; if (n - i < 8) return false; uint32_t c, l; memcpy(&c, p + i, 4); memcpy(&l, p + i + 4, 4); i += 8; if (c != crc32((const uint8_t*)o.data(), o.size()) || l != (uint32_t)o.size()) return false; if (out.empty()) out.swap(o); else out += o; } return true;
}
static void deflateRaw(const uint8_t* p, size_t n, std::string& o) {  // LZ77 con cadenas de hash y Huffman dinámico por bloque
    uint64_t bb = 0; int bn = 0; auto put = [&](uint32_t v, int k) { bb |= (uint64_t)v << bn; bn += k; while (bn >= 8) { o += (char)bb; bb >>= 8; bn -= 8; } }; struct Sym { uint16_t lit, dist; }; std::vector<Sym> sy; std::vector<int32_t> head(32768, -1), prev(32768, -1); auto H = [&](size_t i) { return ((p[i] << 10) ^ (p[i + 1] << 5) ^ p[i + 2]) & 32767; };
    auto lens = [](std::vector<uint32_t> f, int maxb) { int n = (int)f.size(); std::vector<uint8_t> L(n); for (;;) { struct N { uint32_t f; int a, b; }; std::vector<N> t; using Q = std::pair<uint32_t, int>; std::priority_queue<Q, std::vector<Q>, std::greater<Q>> q; for (int i = 0; i < n; i++) if (f[i]) { q.push({f[i], (int)t.size()}); t.push_back({f[i], -1, i}); } std::fill(L.begin(), L.end(), 0); if (q.empty()) return L; if (q.size() == 1) { L[t[0].b] = 1; return L; } while (q.size() > 1) { auto a = q.top(); q.pop(); auto b = q.top(); q.pop(); q.push({a.first + b.first, (int)t.size()}); t.push_back({a.first + b.first, a.second, b.second}); } int mx = 0; std::vector<std::pair<int, int>> st{{(int)t.size() - 1, 0}}; while (!st.empty()) { auto [i, d] = st.back(); st.pop_back(); if (t[i].a < 0) { L[t[i].b] = (uint8_t)std::min(d, 255); mx = std::max(mx, d); } else { st.push_back({t[i].a, d + 1}); st.push_back({t[i].b, d + 1}); } } if (mx <= maxb) return L; for (auto& x : f) if (x) x = (x >> 2) + 1; } };
    auto codes = [](const std::vector<uint8_t>& L) { std::vector<uint16_t> c(L.size()); int cnt[16] = {}, nx[16] = {}; for (auto l : L) cnt[l]++; cnt[0] = 0; int k = 0; for (int i = 1; i < 16; i++) { k = (k + cnt[i - 1]) << 1; nx[i] = k; } for (size_t i = 0; i < L.size(); i++) if (L[i]) { int v = nx[L[i]]++, r = 0; for (int b = 0; b < L[i]; b++) r |= (v >> b & 1) << (L[i] - 1 - b); c[i] = (uint16_t)r; } return c; };
    static const auto lc = [] { std::array<uint8_t, 259> a{}; for (int i = 0; i < 29; i++) for (int l = LB[i]; l < (i < 28 ? LB[i + 1] : 259); l++) a[l] = (uint8_t)i; a[258] = 28; return a; }(); auto dc = [](int d) { int i = 29; while (DB[i] > d) i--; return i; };
    auto flush = [&](bool last) {
        std::vector<uint32_t> fl(286), fd(30); for (auto& s : sy) if (s.dist) { fl[257 + lc[s.lit]]++; fd[dc(s.dist)]++; } else fl[s.lit]++; fl[256]++; auto L = lens(fl, 15), D = lens(fd, 15); if (std::all_of(D.begin(), D.end(), [](auto x) { return !x; })) D[0] = 1; auto cl = codes(L), cd = codes(D); int nl = 286, nd = 30; while (nl > 257 && !L[nl - 1]) nl--; while (nd > 1 && !D[nd - 1]) nd--;
        std::vector<uint8_t> all(L.begin(), L.begin() + nl); all.insert(all.end(), D.begin(), D.begin() + nd); std::vector<std::pair<int, int>> rl; for (size_t i = 0; i < all.size();) { size_t j = i; while (j < all.size() && all[j] == all[i]) j++; int r = (int)(j - i), v = all[i]; i = j; if (!v) { while (r >= 11) { int k = std::min(r, 138); rl.push_back({18, k - 11}); r -= k; } if (r >= 3) { rl.push_back({17, r - 3}); r = 0; } } else { rl.push_back({v, 0}); r--; while (r >= 3) { int k = std::min(r, 6); rl.push_back({16, k - 3}); r -= k; } } while (r-- > 0) rl.push_back({v, 0}); }
        std::vector<uint32_t> fc(19); for (auto& x : rl) fc[x.first]++; auto C = lens(fc, 7); auto cc = codes(C); static const uint8_t ord[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15}; int nc = 19; while (nc > 4 && !C[ord[nc - 1]]) nc--; put(last, 1); put(2, 2); put(nl - 257, 5); put(nd - 1, 5); put(nc - 4, 4); for (int i = 0; i < nc; i++) put(C[ord[i]], 3); for (auto& x : rl) { put(cc[x.first], C[x.first]); if (x.first == 16) put(x.second, 2); else if (x.first == 17) put(x.second, 3); else if (x.first == 18) put(x.second, 7); }
        for (auto& s : sy) { if (!s.dist) { put(cl[s.lit], L[s.lit]); continue; } int k = lc[s.lit]; put(cl[257 + k], L[257 + k]); put(s.lit - LB[k], LE[k]); int d = dc(s.dist); put(cd[d], D[d]); put(s.dist - DB[d], DE[d]); } put(cl[256], L[256]); sy.clear(); };
    for (size_t i = 0; i < n;) { int bl = 0, bd = 0; if (i + 3 <= n) { int h = H(i), c = head[h], tries = 48, mx = (int)std::min<size_t>(258, n - i); while (c >= 0 && (int64_t)i - c <= 32768 && tries--) { if (p[c + bl] == p[i + bl] || !bl) { int l = 0; while (l < mx && p[c + l] == p[i + l]) l++; if (l > bl) { bl = l; bd = (int)(i - c); if (l == mx) break; } } int nx = prev[c & 32767]; if (nx >= c) break; c = nx; } } size_t adv = 1; if (bl >= 3) { sy.push_back({(uint16_t)bl, (uint16_t)bd}); adv = bl; } else sy.push_back({p[i], 0}); for (size_t k = 0; k < adv; k++, i++) if (i + 3 <= n) { int h = H(i); prev[i & 32767] = head[h]; head[h] = (int32_t)i; } if (sy.size() >= 32000 && i < n) flush(false); }
    flush(true); if (bn) put(0, 8 - bn);
}
std::string deflateData(const std::string& f, const uint8_t* p, size_t n) { std::string o; auto le = [&](uint32_t v) { o.append((char*)&v, 4); }; if (f == "gzip") o.assign("\x1f\x8b\x08\0\0\0\0\0\0\xff", 10); else if (f == "deflate") o.assign("\x78\x9c", 2); deflateRaw(p, n, o); if (f == "gzip") { le(crc32(p, n)); le((uint32_t)n); } else if (f == "deflate") { uint32_t a = adler(p, n); for (int i = 24; i >= 0; i -= 8) o += (char)(a >> i); } return o; }
std::string sha256(const uint8_t* p, size_t n) {
    static const uint32_t K[] = {0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}; std::string m((const char*)p, n); m += (char)0x80; while (m.size() % 64 != 56) m += '\0'; for (int i = 56; i >= 0; i -= 8) m += (char)((uint64_t)n * 8 >> i); auto rr = [](uint32_t x, int k) { return x >> k | x << (32 - k); };
    for (size_t o = 0; o < m.size(); o += 64) { uint32_t w[64]; for (int i = 0; i < 16; i++) w[i] = (uint32_t)(uint8_t)m[o + i * 4] << 24 | (uint8_t)m[o + i * 4 + 1] << 16 | (uint8_t)m[o + i * 4 + 2] << 8 | (uint8_t)m[o + i * 4 + 3]; for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (rr(w[i - 15], 7) ^ rr(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (rr(w[i - 2], 17) ^ rr(w[i - 2], 19) ^ w[i - 2] >> 10); uint32_t v[8]; memcpy(v, h, 32); for (int i = 0; i < 64; i++) { uint32_t a = v[7] + (rr(v[4], 6) ^ rr(v[4], 11) ^ rr(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i], b = (rr(v[0], 2) ^ rr(v[0], 13) ^ rr(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2])); memmove(v + 1, v, 28); v[4] += a; v[0] = a + b; } for (int i = 0; i < 8; i++) h[i] += v[i]; }
    std::string r; for (uint32_t x : h) for (int i = 24; i >= 0; i -= 8) r += (char)(x >> i); return r;
}
// ---------------------------------------------------------------- operaciones
bool WebHost::source(const std::string& url, std::string& src) {
    if (url.rfind("blob:", 0) == 0) { auto b = blobs->get(url); if (!b) return false; src = *b; return true; }
    if (url.rfind("data:", 0) == 0) { size_t c = url.find(','); if (c == std::string::npos) return false; std::string d = url.substr(c + 1); if (url.substr(0, c).find(";base64") != std::string::npos) return base64Decode(d, src); for (size_t i = 0; i < d.size(); i++) if (d[i] == '%' && i + 2 < d.size()) { src += (char)strtol(d.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; } else src += d[i]; return true; }
    std::string u = url.rfind("w2n://app/", 0) == 0 ? url.substr(10) : url; if (u.find("://") != std::string::npos) return false; bool ok; src = res->text(resolvePath(base, u.substr(0, u.find_first_of("?#"))), &ok); return ok;
}
Store& WebHost::data() { if (!store) { std::string e; store = Store::open(dataDir, e); if (!store) throw std::runtime_error("no se pudo abrir la base de datos: " + e); } return *store; }
bool WebHost::op(const std::string& op, std::vector<JsVal>& a, JsVal& out) {
    auto str = [&](size_t i) -> const std::string& { static const std::string e; if (i < a.size()) if (auto* s = std::get_if<std::string>(&a[i])) return *s; return e; }; auto bytes = [&](size_t i) { if (i < a.size()) if (auto* b = std::get_if<Bytes>(&a[i])) return *b; return Bytes(); };
    if (op == "now") { static const double t0 = monotonicMs(); out = monotonicMs() - t0; return true; }
    if (op == "sql") { out = data().run(str(0), a, 1, false); return true; } if (op == "sqlr") { out = data().run(str(0), a, 1, true); return true; } if (op == "sql.size") { out = data().size(); return true; }
    if (op == "utf8.enc") { out = Bytes(str(0)); return true; } if (op == "utf8.dec") { auto b = bytes(0); out = sanitizeUtf8(b.data, b.size); return true; } if (op == "utf8.ok") { auto b = bytes(0); bool ok; sanitizeUtf8(b.data, b.size, &ok); out = ok; return true; }
    if (op == "b64.enc") { auto b = bytes(0); out = base64Encode(b.data, b.size); return true; } if (op == "b64.dec") { std::string o; if (base64Decode(str(0), o)) out = Bytes(std::move(o)); return true; }
    if (op == "random") { size_t n = (size_t)std::min(65536., std::get<double>(a.at(0))); static thread_local std::random_device rd; std::string o(n, 0); for (size_t i = 0; i < n; i += 4) { uint32_t v = rd(); memcpy(&o[i], &v, std::min<size_t>(4, n - i)); } out = Bytes(std::move(o)); return true; }
    if (op == "sha256") { auto b = bytes(0); out = Bytes(sha256(b.data, b.size)); return true; } if (op == "inflate") { auto b = bytes(1); std::string o; if (inflateData(str(0), b.data, b.size, o)) out = Bytes(std::move(o)); return true; } if (op == "deflate") { auto b = bytes(1); out = Bytes(deflateData(str(0), b.data, b.size)); return true; }
    if (op == "blob.put") { auto b = bytes(2); std::lock_guard<std::mutex> l(blobs->m); blobs->all[str(0)] = {str(1), std::make_shared<std::string>((const char*)b.data, b.size)}; return true; } if (op == "blob.del") { std::lock_guard<std::mutex> l(blobs->m); blobs->all.erase(str(0)); return true; } if (op == "blob.get") { if (auto b = blobs->get(str(0))) out = Bytes(*b); return true; } if (op == "blob.type") { std::string t; blobs->get(str(0), &t); out = t; return true; }
    if (op == "bytes") { Blob b; if (res->read(resolvePath(base, str(0)), b)) out = Bytes(std::string((const char*)b.data, b.size)); return true; } if (op == "script") { std::string s; if (source(str(0), s)) out = s; return true; }
    if (op == "sys") { std::string miss = man ? missingPermission(*man, str(0), str(1)) : "?"; if (!miss.empty()) throw std::runtime_error("permiso denegado: agrega \"" + miss + "\" a \"permissions\" en w2n.json"); if (!sys) throw std::runtime_error("no disponible aquí: " + str(0)); auto b = bytes(2); out = (double)sys->open(str(0), str(1), std::string((const char*)b.data, b.size)); return true; }
    if (op == "sys.send" || op == "sys.close") { uint32_t id = a.empty() || !std::get_if<double>(&a[0]) ? 0 : (uint32_t)std::get<double>(a[0]); if (sys) { if (op == "sys.close") sys->close(id); else { auto b = bytes(3); sys->send(id, str(1), str(2), std::string((const char*)b.data, b.size)); } } return true; }
    if (op == "where") { size_t i = base.rfind('/'); out = i == std::string::npos ? std::string() : base.substr(0, i + 1); return true; }
    if (op == "allowed") { out = man && missingPermission(*man, str(0), str(1)).empty(); return true; }
    if (op == "cores") { out = (double)std::max(1u, std::thread::hardware_concurrency()); return true; } if (op == "platform") { out = std::string(platformName(platform)); return true; }
    if (op.rfind("kv.", 0) == 0) {  // registros de IndexedDB: carpeta de datos / kv / espacio / clave
        std::string ns; for (unsigned char c : str(0)) { char h[3]; snprintf(h, 3, "%02x", c); ns += isalnum(c) || c == '_' ? std::string(1, (char)c) : std::string("-") + h; } fs::path d = u8p(dataDir) / "kv" / ns; std::error_code ec; const std::string& k = str(1); for (char c : k) if (!isalnum((unsigned char)c)) throw std::runtime_error("clave de registro no válida");
        if (op == "kv.get") { std::ifstream f(d / k, std::ios::binary); if (f) out = Bytes(std::string((std::istreambuf_iterator<char>(f)), {})); return true; } if (op == "kv.list") { std::string r; for (auto it = fs::directory_iterator(d, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) { std::string n = it->path().filename().string(); if (n.find('.') == std::string::npos) r += (r.empty() ? "" : "\n") + n; } out = r; return true; }
        if (op == "kv.put") { auto b = bytes(2); fs::create_directories(d, ec); fs::path t = d / (k + ".tmp"); { std::ofstream f(t, std::ios::binary); f.write((const char*)b.data, (std::streamsize)b.size); if (!f) throw std::runtime_error("no se pudo guardar el registro"); } fs::rename(t, d / k, ec); if (ec) throw std::runtime_error("no se pudo guardar el registro"); return true; } if (op == "kv.del") { fs::remove(d / k, ec); return true; } if (op == "kv.drop") { fs::remove_all(d, ec); return true; }
    }
    return false;
}
// ---------------------------------------------------------------- workers
struct WorkerThread::State { std::mutex m; std::condition_variable cv; struct In { uint32_t sys = 0; std::string ev, json, data; }; std::deque<In> in; std::atomic<bool> stop{false}; WebHost h; std::string js, url, name; bool module; Post out; std::function<void()> body; };
WorkerThread::WorkerThread(WebHost h, std::string js, std::string url, std::string name, bool module, Post out) : s_(std::make_shared<State>()) {
    auto s = s_; s->h = std::move(h); s->js = std::move(js); s->url = std::move(url); s->name = std::move(name); s->module = module; s->out = std::move(out); s->h.store.reset();
    std::weak_ptr<State> w = s; if (s->h.link) s->h.sys = std::make_shared<SysSessions>(s->h.link, [w](uint32_t id, std::string ev, std::string j, std::string d) { if (auto s = w.lock()) { { std::lock_guard<std::mutex> l(s->m); s->in.push_back({id, std::move(ev), std::move(j), std::move(d)}); } s->cv.notify_all(); } });
    s->body = [s] {
        std::string src, err; if (!s->h.source(s->url, src)) { s->out("error", "no se pudo cargar el worker: " + s->url.substr(0, 200)); return; } bool close = false; using T = std::pair<double, uint32_t>; std::priority_queue<T, std::vector<T>, std::greater<T>> timers;
        auto eng = makeJsEngine(s->js, [&](const std::string& op, std::vector<JsVal>& a) -> JsVal { JsVal r; if (op == "timer") { timers.push({monotonicMs() + std::get<double>(a.at(1)), (uint32_t)std::get<double>(a.at(0))}); return r; } if (s->h.op(op, a, r)) return r; if (op == "werror") { s->out("error", std::get<std::string>(a.at(0))); return JsVal(); } if (op == "post") { auto& b = std::get<Bytes>(a.at(0)); s->out("message", std::string((const char*)b.data, b.size)); return r; } if (op == "close") { close = true; return r; } if (op == "lang") return systemLanguage(); if (op == "log") { s->out("log", std::get<std::string>(a.at(0)) + "\n" + std::get<std::string>(a.at(1))); return r; } if (op.rfind("worker.", 0) == 0) throw std::runtime_error("un worker no puede crear otros workers en Web2Native"); throw std::runtime_error("no disponible en un worker: " + op); }, [s](const std::string& p, std::string& o) { return s->h.source(p, o); });
        if (!eng) { s->out("error", "motor de JS no disponible: " + s->js); return; } auto jobs = [&] { std::string e; eng->runJobs(e); if (!e.empty()) s->out("error", e); }; if (!eng->eval(std::string(kCommonJs, kCommonJsLen), "w2n:common", false, err)) { s->out("error", err); return; } eng->call("__asWorker", {s->name}, err); if (!eng->eval(src, s->url.rfind("data:", 0) == 0 ? s->url.substr(0, 80) : s->url.rfind("w2n://app/", 0) == 0 ? s->url.substr(10) : s->url, s->module, err) || !err.empty()) s->out("error", err); jobs();
        while (!s->stop && !close) {
            std::deque<State::In> q; { std::unique_lock<std::mutex> l(s->m); auto ready = [&] { return s->stop || !s->in.empty(); }; if (timers.empty()) s->cv.wait_for(l, std::chrono::milliseconds(50), ready); else { double d = timers.top().first - monotonicMs(); if (d > 0) s->cv.wait_for(l, std::chrono::duration<double, std::milli>(std::min(d, 50.)), ready); } q.swap(s->in); } if (s->stop) break;
            for (auto& d : q) { std::string e; if (d.sys) eng->call("__sys", {(double)d.sys, d.ev, d.json, d.data.empty() ? JsVal() : JsVal(Bytes(std::move(d.data)))}, e); else eng->call("__msg", {Bytes(std::move(d.data))}, e); if (!e.empty()) s->out("error", e); jobs(); if (s->stop || close) break; }
            while (!s->stop && !close && !timers.empty() && timers.top().first <= monotonicMs()) { uint32_t id = timers.top().second; timers.pop(); std::string e; eng->call("__timer", {(double)id}, e); if (!e.empty()) s->out("error", e); jobs(); } jobs();
        }
    };
#ifdef _WIN32
    std::thread([s] { s->body(); s->body = nullptr; }).detach();
#else  // los hilos secundarios de Apple solo tienen 512 KB de pila: el motor de JS necesita más
    pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 8 << 20); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED); auto* p = new std::shared_ptr<State>(s); pthread_t t; if (pthread_create(&t, &at, [](void* x) -> void* { std::unique_ptr<std::shared_ptr<State>> q((std::shared_ptr<State>*)x); auto b = std::move((*q)->body); (*q)->body = nullptr; b(); return nullptr; }, p)) { delete p; s->out("error", "no se pudo crear el hilo"); } pthread_attr_destroy(&at);
#endif
}
WorkerThread::~WorkerThread() { stop(); }
void WorkerThread::post(std::string d) { { std::lock_guard<std::mutex> l(s_->m); s_->in.push_back({0, "", "", std::move(d)}); } s_->cv.notify_all(); }
void WorkerThread::stop() { s_->stop = true; s_->cv.notify_all(); }
}  // namespace w2n
