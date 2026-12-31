// Web2Native — código compartido entre AppKit (macOS) y UIKit (iOS): fuentes, colores, texto y dibujo de cajas.
#pragma once
#ifdef W2N_GNUSTEP  // compilación de prueba en Linux: GNUstep implementa la API de AppKit, sin ARC ni CoreAnimation
#import <AppKit/AppKit.h>
#define W2N_MAC 1
#define W2N_WEAK __unsafe_unretained
#define W2N_KEEP(x) [(x) retain]
// GNUstep no incluye CoreGraphics: sus tipos de geometría equivalen a los de Foundation.
typedef NSPoint CGPoint; typedef NSSize CGSize; typedef NSRect CGRect; struct CGAffineTransform { CGFloat a, b, c, d, tx, ty; };
#define CGPointMake NSMakePoint
#define CGSizeMake NSMakeSize
#define CGRectMake NSMakeRect
#define CGRectInset NSInsetRect
#define CGRectOffset NSOffsetRect
#define CGRectGetMidX NSMidX
#define CGRectGetMidY NSMidY
#define CGRectGetMaxX NSMaxX
#define CGRectGetMaxY NSMaxY
#define CGRectContainsPoint(r, p) NSPointInRect(p, r)
#else
#import <TargetConditionals.h>
#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
#define W2N_MAC 0
#else
#import <AppKit/AppKit.h>
#define W2N_MAC 1
#endif
#define W2N_KEEP(x) (x)
#define W2N_WEAK __weak
#endif
#include "../../core/app.h"

#if W2N_MAC
typedef NSColor W2NColor; typedef NSFont W2NFont; typedef NSBezierPath W2NPath; typedef NSImage W2NImage; typedef NSEdgeInsets W2NInsets;
#else
typedef UIColor W2NColor; typedef UIFont W2NFont; typedef UIBezierPath W2NPath; typedef UIImage W2NImage; typedef UIEdgeInsets W2NInsets;
#endif

#ifdef W2N_GNUSTEP
#define W2N_INIT_SIZE initWithContainerSize
#define W2N_SET_SIZE setContainerSize
#else
#define W2N_INIT_SIZE initWithSize
#define W2N_SET_SIZE setSize
#endif

namespace w2n::apple {
NSString* str(const std::string& s);
std::string str(NSString* s);
W2NColor* color(const Color& c);
W2NColor* systemColor(SysColor c);
Color resolveColor(W2NColor* c);                                   // color dinámico -> RGBA con el aspecto actual
W2NFont* font(const std::vector<std::string>& family, float size, int weight, bool italic);
#if W2N_MAC
void oneLine(NSTextField* t, bool native);                         // campo de una sola línea que se desplaza
#endif
#if W2N_MAC && !defined(W2N_GNUSTEP)
CGRect fieldFrame(NSTextField* t, CGRect content);                 // marco de un campo sin borde para que su texto quede centrado en content, como en la web
#endif
void registerFont(const FontFaceInfo& f, NSData* data);
W2NImage* image(const Blob& b);

// Texto con TextKit: el mismo motor mide y dibuja, así que las líneas coinciden siempre.
extern NSString* const kShadowsAttr;                               // segunda sombra y siguientes: las dibuja W2NLayoutManager
extern NSString* const kRunAttr;                                   // NSNumber con el índice del run
NSAttributedString* attributed(const TextContent& t);
NSLayoutManager* makeLayoutManager();                             // [[NSLayoutManager alloc] init] con cssLines(). El que llama es el dueño
void cssLines(NSLayoutManager* lm);                                // calcula el alto y la línea base de cada línea con las reglas de CSS. Todo NSLayoutManager que use attributed() lo necesita
NSLayoutManager* newLayoutManager();
struct TextLayout { NSTextStorage* storage; NSLayoutManager* manager; NSTextContainer* container; };
TextMetrics measure(const TextContent& t, float maxW);
float slack(const TextContent& t);                                 // holgura para el espacio que letter-spacing agrega tras la última letra
int runAt(NSLayoutManager* lm, NSTextContainer* tc, NSTextStorage* ts, CGPoint p);
float lineShift(NSLayoutManager* lm, NSUInteger c);                // cuánto más abajo se dibuja la línea del carácter c de donde la cree UIKit

// Dibujo de fondo, bordes, degradados y sombras. bounds: border box.
void drawBox(const ViewStyle& s, CGRect bounds);
void drawShadows(const ViewStyle& s, CGRect box);                  // sombras externas, alrededor de box
W2NPath* roundedPath(CGRect r, const float radius[4]);
void drawImage(W2NImage* img, CGRect box, ObjectFit fit, bool pixelated = false);
CGAffineTransform transformFor(const ViewStyle& s, CGFloat w, CGFloat h);  // con origen en la esquina de la vista
bool isIdentity(const float m[6]); bool isTranslation(const float m[6]); bool rotateScale(const float m[6], double& sx, double& sy, double& degrees);  // falso si hay reflejo o sesgo
std::string dataDir(const std::string& appId);
}  // namespace w2n::apple

// Cambios que la persona hace en un editor (contenteditable). Observa el NSTextStorage: así recibe también dictado, corrección, deshacer y métodos de entrada.
#ifdef W2N_GNUSTEP
@protocol NSTextStorageDelegate <NSObject> @end
#endif
struct W2NEdit { int start, removed; std::string text; };
@interface W2NEdits : NSObject <NSTextStorageDelegate> {
@public
    bool quiet; std::vector<W2NEdit> log; std::function<void(const W2NEdit&)> send; W2N_WEAK id view;  // NSTextView o UITextView
}
- (void)put:(const w2n::TextContent&)t;    // texto que pide el núcleo: el mismo texto conserva el cursor y la palabra sin confirmar
- (void)flush;                             // envía los cambios pendientes
@end
void w2nSelect(id view, int a, int b);     // selección en un NSTextView o UITextView
