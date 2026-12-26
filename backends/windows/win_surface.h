// Web2Native — Canvas 2D, SVG y fondos con Direct2D y DirectWrite; WebGL sobre el OpenGL del sistema; audio comprimido con Media Foundation.
#pragma once
#include "../../core/backend.h"
namespace w2n::win {
std::shared_ptr<Surface2D> makeSurface(int w, int h);
std::shared_ptr<Surface2D> decodeSurface(const Blob& b);
void copyPixels(Surface2D& s, uint8_t* bgra, int k = 1);  // BGRA premultiplicado; k: ampliación entera sin suavizado
std::shared_ptr<Surface2D> paintDecoration(const ViewStyle& s, float w, float h, float scale, const std::function<Color(Color)>& resolve);
void addFontFile(const std::wstring& path);                // @font-face
bool decodeAudio(const uint8_t* p, size_t n, AudioData& out);
std::unique_ptr<GlContext> makeGl();
}  // namespace w2n::win
