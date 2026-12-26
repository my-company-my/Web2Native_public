// Web2Native — WebGL 1 y 2 sobre el OpenGL del sistema: OpenGL ES 3 o OpenGL 3.3+ (perfil core).
#pragma once
#include <functional>
#include <memory>
#include "backend.h"
#include "js.h"
namespace w2n {
class WebGl {
public:
    struct I;
    static std::unique_ptr<WebGl> create(std::unique_ptr<GlContext> c, int version, int w, int h, bool alpha, bool depth, bool stencil, bool aa, bool preserve, std::string& err);
    ~WebGl(); static std::string table();                 // nombres de las funciones, en el orden de sus códigos
    JsVal call(int fn, std::vector<JsVal>& a);            // a[0] código, a[1] contexto, a[2]… argumentos
    void resize(int w, int h); bool dirty() const; void present(ViewId v, const std::function<std::shared_ptr<Surface2D>()>& fallback, bool visible); void readAll(uint8_t* rgba);  // filas de arriba hacia abajo
    int width() const; int height() const; std::function<std::shared_ptr<Surface2D>(uint32_t canvas, const std::string& src)> image;
private:
    std::unique_ptr<I> p; WebGl();
};
}  // namespace w2n
