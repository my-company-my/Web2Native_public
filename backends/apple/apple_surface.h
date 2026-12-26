// Web2Native — dibujo compartido por macOS e iOS.
#pragma once
#ifdef W2N_OPAL  // pruebas en Linux
#include <CoreGraphics/CoreGraphics.h>
#include "../../core/backend.h"
#else
#import "apple_common.h"
#import <QuartzCore/QuartzCore.h>
#endif
namespace w2n::apple {
std::shared_ptr<Surface2D> makeSurface(int w, int h);
CGImageRef surfaceImage(Surface2D& s);  // copia del contenido; quien llama la libera
#ifndef W2N_OPAL
std::shared_ptr<Surface2D> decodeSurface(const Blob& b);
bool decodeAudio(const uint8_t* p, size_t n, AudioData& out);
std::unique_ptr<GlContext> makeGl(std::function<CALayer*(ViewId)> layer);  // layer: capa que muestra el lienzo de una vista
#endif
}  // namespace w2n::apple
