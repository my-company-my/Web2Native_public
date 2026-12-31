// Web2Native — canvas 2D y dibujo de SVG sobre Surface2D.
#pragma once
#include <functional>
#include <map>
#include <set>
#include "backend.h"
#include "dom.h"
#include "js.h"
namespace w2n {
class CanvasHost {
public:
    std::function<std::shared_ptr<Surface2D>(int, int)> make; std::function<std::shared_ptr<Surface2D>(const std::string& src)> image; std::function<std::shared_ptr<Surface2D>(const Blob&)> decode; std::function<void()> touched; std::function<void(const std::string&)> warn;
    JsVal op(int code, std::vector<JsVal>& a);
    std::shared_ptr<Surface2D> surface(uint32_t id); std::vector<uint32_t> takeDirty(); void clear() { objs_.clear(); dirty_.clear(); }
    void put(uint32_t id, std::shared_ptr<Surface2D> s) { auto& o = objs_[id]; o.s = s; o.w = s->w; o.h = s->h; mark(id); } bool frame(uint32_t id, int w, int h, const uint8_t* rgba);  // video en vivo
    uint32_t adopt(std::shared_ptr<Surface2D> s);                                 // crea un canvas a partir de una superficie (ImageBitmap)
private:
    struct St { Mat m; Draw2 d; Stroke2 ln; Font2 font; std::shared_ptr<Paint2> fill, stroke; uint8_t align = 0, base = 0; };  // align: start, left, center, right, end · base: alphabetic, top, hanging, middle, ideographic, bottom
    struct Obj { std::shared_ptr<Surface2D> s; std::vector<St> st; St c; Path2 p; std::shared_ptr<Paint2> paint; int w = 0, h = 0; };
    std::map<uint32_t, Obj> objs_; uint32_t next_ = 1; std::set<uint32_t> dirty_; void mark(uint32_t id) { if (dirty_.insert(id).second && touched) touched(); } Surface2D* ensure(Obj& o);
};
std::string encodePng(int w, int h, const uint8_t* rgba);
Rgba toRgba(const Color& c, const Color& current);
// Dibuja un <svg> del DOM. w y h: tamaño CSS del elemento; scale: píxeles por unidad CSS. resolve: colores del sistema.
void paintSvg(Surface2D& s, const Node* svg, float w, float h, float scale, const std::function<Color(Color)>& resolve, const std::function<std::shared_ptr<Surface2D>(const std::string&)>& image);
// CSS mezcla los colores con el alfa ya multiplicado; las API de cada sistema, no. Se cambian las paradas para que el resultado sea el mismo.
void premultipliedStops(std::vector<std::pair<float, Rgba>>& stops);
struct BgBox { float w, h, pad[4], radius[4]; };  // tamaño de la caja, ancho de los bordes y radios
// Pinta background-image cuando no es un degradado simple. image(url, w, h) devuelve la imagen; con w y h > 0, los SVG se dibujan a ese tamaño en píxeles.
void paintBackground(Surface2D& s, const BgBox& b, float scale, const std::string& images, const std::string& size, const std::string& pos, const std::string& repeat, const std::function<Rgba(Color)>& col, const std::function<bool(const std::string&, float&, float&)>& natural, const std::function<std::shared_ptr<Surface2D>(const std::string&, int, int)>& image);
std::vector<float> clipPolygon(const std::string& css, float w, float h);  // clip-path como polígono: x0, y0, x1, y1…
void svgSize(const Node* svg, float& w, float& h, float& ratio);                 // tamaño natural; 0 si no lo define
uint64_t svgHash(const Node* n, uint64_t h = 1469598103934665603ull);              // cambia cuando cambia lo que se dibuja
}  // namespace w2n
