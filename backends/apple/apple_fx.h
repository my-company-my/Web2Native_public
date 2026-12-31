// Web2Native — filter, backdrop-filter y mix-blend-mode en macOS e iOS.
#pragma once
#include "apple_common.h"
#import <QuartzCore/QuartzCore.h>
namespace w2n::apple {
#if W2N_MAC
void applyEffects(NSView* v, const ViewStyle& s);  // Core Image en la capa: el sistema lo repite en cada cuadro
#else
bool hasEffects(const ViewStyle& s);
// iOS no permite filtros en CALayer con API pública. El núcleo calcula la imagen filtrada y una capa la muestra encima; la vista original queda oculta con una máscara, pero recibe los toques.
void applyBlend(UIView* v, const ViewStyle& s); void refreshEffects(UIView* v, UIView* page, const ViewStyle& s); void clearEffects(UIView* v);
#endif
}  // namespace w2n::apple
