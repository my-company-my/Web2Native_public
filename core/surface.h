// Web2Native — superficie de dibujo 2D. El núcleo resuelve el estado del canvas y del SVG; cada plataforma pinta con su API:
// CoreGraphics (macOS, iOS), android.graphics (Android), Direct2D (Windows) y cairo (solo pruebas en Linux).
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace w2n {
struct Mat { float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;  // x' = a·x + c·y + e, y' = b·x + d·y + f
    Mat operator*(const Mat& o) const { return {a * o.a + c * o.b, b * o.a + d * o.b, a * o.c + c * o.d, b * o.c + d * o.d, a * o.e + c * o.f + e, b * o.e + d * o.f + f}; }
    void map(float x, float y, float& X, float& Y) const { X = a * x + c * y + e; Y = b * x + d * y + f; } float det() const { return a * d - b * c; }
    bool invert(Mat& o) const { float t = det(); if (!(t > 1e-12f || t < -1e-12f)) return false; o = {d / t, -b / t, -c / t, a / t, (c * f - d * e) / t, (b * e - a * f) / t}; return true; } bool operator==(const Mat&) const = default; };
struct Path2 {  // M y L usan 1 punto, C usa 3, Z ninguno. Los arcos y las cuadráticas ya vienen convertidos a cúbicas.
    std::vector<uint8_t> v; std::vector<float> p; enum : uint8_t { M, L, C, Z };
    void move(float x, float y) { v.push_back(M); p.insert(p.end(), {x, y}); } void line(float x, float y) { if (v.empty()) return move(x, y); v.push_back(L); p.insert(p.end(), {x, y}); } void cubic(float a, float b, float c, float d, float x, float y) { if (v.empty()) move(a, b); v.push_back(C); p.insert(p.end(), {a, b, c, d, x, y}); } void quad(float a, float b, float x, float y) { float X = 0, Y = 0; last(X, Y, a, b); cubic(X + (a - X) * 2 / 3, Y + (b - Y) * 2 / 3, x + (a - x) * 2 / 3, y + (b - y) * 2 / 3, x, y); }
    void close() { if (!v.empty() && v.back() != Z) v.push_back(Z); } void last(float& x, float& y, float dx = 0, float dy = 0) const; void rect(float x, float y, float w, float h) { move(x, y); line(x + w, y); line(x + w, y + h); line(x, y + h); close(); } void round(float x, float y, float w, float h, const float r[8]);
    void arc(float cx, float cy, float rx, float ry, float rot, float a0, float a1, bool ccw); void append(const Path2& o, const Mat& m); void map(const Mat& m) { for (size_t i = 0; i + 1 < p.size(); i += 2) m.map(p[i], p[i + 1], p[i], p[i + 1]); }
    bool contains(float x, float y, bool evenodd) const; bool svg(const std::string& d); void bounds(float o[4]) const; bool empty() const { return v.empty(); }
};
struct Rgba { float r = 0, g = 0, b = 0, a = 1; };
class Surface2D;
struct Paint2 { enum K : uint8_t { Solid, Linear, Radial, Conic, Pattern } kind = Solid; Rgba color; float g[6] = {};  // lineal: x0 y0 x1 y1 · radial: x0 y0 r0 x1 y1 r1 · cónico: ángulo x y
    std::vector<std::pair<float, Rgba>> stops; std::shared_ptr<Surface2D> image; bool repeatX = true, repeatY = true; Mat m; };
enum class Blend : uint8_t { SrcOver, SrcIn, SrcOut, SrcAtop, DstOver, DstIn, DstOut, DstAtop, Lighter, Copy, Xor, Multiply, Screen, Overlay, Darken, Lighten, ColorDodge, ColorBurn, HardLight, SoftLight, Difference, Exclusion, Hue, Saturation, ColorB, Luminosity };
struct Draw2 { Mat m; float alpha = 1; Blend blend = Blend::SrcOver; Rgba shadow{0, 0, 0, 0}; float sx = 0, sy = 0, blur = 0; bool smooth = true, shadowOnly = false; bool hasShadow() const { return shadow.a > 0 && (sx || sy || blur > 0); } };
struct Stroke2 { float width = 1, miter = 10, dashOffset = 0; uint8_t cap = 0, join = 0; std::vector<float> dash; };  // cap: butt, round, square · join: miter, round, bevel
struct Font2 { std::vector<std::string> family{"sans-serif"}; float size = 10; int weight = 400; bool italic = false; float spacing = 0; bool operator==(const Font2&) const = default; };
struct TextM { float w = 0, ascent = 0, descent = 0, left = 0, right = 0, top = 0, bottom = 0; };  // ascent y descent: de la fuente; top, bottom, left, right: de la tinta
class Surface2D {
public:
    virtual ~Surface2D() = default; int w = 0, h = 0;
    virtual void save() = 0; virtual void restore() = 0;                      // solo guarda el recorte
    virtual void clip(const Path2& p, bool evenodd, const Mat& m) = 0;
    virtual void fill(const Path2& p, bool evenodd, const Paint2& c, const Draw2& d) = 0;
    virtual void stroke(const Path2& p, const Stroke2& s, const Paint2& c, const Draw2& d) = 0;
    virtual void text(const std::string& t, float x, float y, const Font2& f, const Paint2& c, const Draw2& d, const Stroke2* outline) = 0;  // y: línea base
    virtual TextM measure(const std::string& t, const Font2& f) = 0;
    virtual void image(Surface2D& s, const float src[4], const float dst[4], const Draw2& d) = 0;  // s es siempre de la misma plataforma
    virtual void clear(const Path2& p, const Mat& m) = 0;                       // deja transparente el área
    virtual void read(int x, int y, int w, int h, uint8_t* rgba) = 0;           // RGBA sin premultiplicar
    virtual void write(int x, int y, int w, int h, const uint8_t* rgba) = 0;    // sin mezcla ni recorte
    virtual void flush() {}
};
}  // namespace w2n
