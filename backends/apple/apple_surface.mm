// Web2Native — Canvas 2D, SVG y fondos con CoreGraphics y CoreText; WebGL sobre el OpenGL del sistema; audio comprimido con AudioToolbox.
// Lo comparten macOS e iOS. En Linux compila con Opal (la implementación de CoreGraphics de GNUstep) para probar el dibujo.
#include "apple_surface.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#ifndef W2N_OPAL
#import <AudioToolbox/AudioToolbox.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#include <dlfcn.h>
#if W2N_MAC
#define GL_SILENCE_DEPRECATION
#import <IOSurface/IOSurface.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/CGLIOSurface.h>
#import <OpenGL/gl3.h>
#else
#define GLES_SILENCE_DEPRECATION
#import <IOSurface/IOSurfaceRef.h>
#import <OpenGLES/EAGL.h>
#import <OpenGLES/EAGLIOSurface.h>
#import <OpenGLES/ES3/gl.h>
#ifndef GL_BGRA_EXT
#define GL_BGRA_EXT 0x80E1
#endif
#endif
#endif
#include "../../core/audio.h"
namespace w2n::apple {
static CGColorSpaceRef srgb() { static CGColorSpaceRef s = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); return s; }
static CGAffineTransform at(const Mat& m) { return CGAffineTransformMake(m.a, m.b, m.c, m.d, m.e, m.f); }
// La superficie es un mapa de bits BGRA premultiplicado. El eje y baja, como en la web.
class CgSurface : public Surface2D {
public:
    CGContextRef c = nullptr;
    CgSurface(int W, int H) { w = W; h = H; c = CGBitmapContextCreate(nullptr, W, H, 8, 0, srgb(), (uint32_t)kCGImageAlphaPremultipliedFirst | (uint32_t)kCGBitmapByteOrder32Little); if (!c) return; memset(CGBitmapContextGetData(c), 0, CGBitmapContextGetBytesPerRow(c) * H); CGContextTranslateCTM(c, 0, H); CGContextScaleCTM(c, 1, -1); }
    ~CgSurface() override { if (c) CGContextRelease(c); }
    CGImageRef snapshot() { return CGBitmapContextCreateImage(c); }
    static void color(CGContextRef k, const Rgba& q, float al, bool stroke) { CGFloat v[4] = {q.r, q.g, q.b, q.a * al}; CGColorRef o = CGColorCreate(srgb(), v); if (stroke) CGContextSetStrokeColorWithColor(k, o); else CGContextSetFillColorWithColor(k, o); CGColorRelease(o); }
    static void path(CGContextRef k, const Path2& p) { CGContextBeginPath(k); size_t i = 0; for (uint8_t v : p.v) { const float* q = p.p.data() + i; if (v == Path2::M) { CGContextMoveToPoint(k, q[0], q[1]); i += 2; } else if (v == Path2::L) { CGContextAddLineToPoint(k, q[0], q[1]); i += 2; } else if (v == Path2::C) { CGContextAddCurveToPoint(k, q[0], q[1], q[2], q[3], q[4], q[5]); i += 6; } else CGContextClosePath(k); } }
    void save() override { CGContextSaveGState(c); } void restore() override { CGContextRestoreGState(c); }
    void clip(const Path2& p, bool eo, const Mat& m) override { Path2 q = p; q.map(m); if (q.empty()) { CGContextClipToRect(c, CGRectMake(0, 0, 0, 0)); return; } path(c, q); if (eo) CGContextEOClip(c); else CGContextClip(c); }
    static CGBlendMode mode(Blend b) { static const CGBlendMode o[] = {kCGBlendModeNormal, kCGBlendModeSourceIn, kCGBlendModeSourceOut, kCGBlendModeSourceAtop, kCGBlendModeDestinationOver, kCGBlendModeDestinationIn, kCGBlendModeDestinationOut, kCGBlendModeDestinationAtop, kCGBlendModePlusLighter, kCGBlendModeCopy, kCGBlendModeXOR, kCGBlendModeMultiply, kCGBlendModeScreen, kCGBlendModeOverlay, kCGBlendModeDarken, kCGBlendModeLighten, kCGBlendModeColorDodge, kCGBlendModeColorBurn, kCGBlendModeHardLight, kCGBlendModeSoftLight, kCGBlendModeDifference, kCGBlendModeExclusion, kCGBlendModeHue, kCGBlendModeSaturation, kCGBlendModeColor, kCGBlendModeLuminosity}; return o[(int)b]; }
    // Dibuja una imagen del tamaño de la superficie sin invertirla.
    void whole(CGImageRef i) { CGContextSaveGState(c); CGContextTranslateCTM(c, 0, h); CGContextScaleCTM(c, 1, -1); CGContextDrawImage(c, CGRectMake(0, 0, w, h), i); CGContextRestoreGState(c); }
    /** simple: la forma usa un color; los degradados y patrones se pintan con un recorte y necesitan una capa para tener sombra. */
    template <class F> void paint(const Draw2& d, bool simple, F&& f) {
        CGContextSaveGState(c); CGContextSetBlendMode(c, mode(d.blend)); if (d.hasShadow()) { CGFloat v[4] = {d.shadow.r, d.shadow.g, d.shadow.b, d.shadow.a}; CGColorRef k = CGColorCreate(srgb(), v); CGContextSetShadowWithColor(c, CGSizeMake(d.sx, -d.sy), d.blur, k); CGColorRelease(k); }
        bool full = d.blend == Blend::SrcIn || d.blend == Blend::SrcOut || d.blend == Blend::DstIn || d.blend == Blend::DstAtop || d.blend == Blend::Copy;  // estos modos también cambian lo que queda fuera de la forma
        if (full) { CgSurface l(w, h); CGContextConcatCTM(l.c, at(d.m)); f(l.c); if (CGImageRef i = l.snapshot()) { whole(i); CGImageRelease(i); } }
        else { bool layer = d.hasShadow() && !simple; if (layer) CGContextBeginTransparencyLayer(c, nullptr); CGContextConcatCTM(c, at(d.m)); f(c); if (layer) CGContextEndTransparencyLayer(c); } CGContextRestoreGState(c);
    }
    // Rellena el recorte actual con un degradado o un patrón. El contexto ya tiene la matriz del dibujo.
    static void shade(CGContextRef k, const Paint2& p, float al, bool smooth) {
        CGContextConcatCTM(k, at(p.m)); if (p.kind == Paint2::Pattern) {
            if (!p.image) return; auto& s = (CgSurface&)*p.image; CGImageRef i = s.snapshot(); if (!i) return; CGContextSetAlpha(k, al); CGContextSetInterpolationQuality(k, smooth ? kCGInterpolationDefault : kCGInterpolationNone); const CGFloat B = 1e5; if (!p.repeatX || !p.repeatY) CGContextClipToRect(k, CGRectMake(p.repeatX ? -B : 0, p.repeatY ? -B : 0, p.repeatX ? 2 * B : s.w, p.repeatY ? 2 * B : s.h)); CGContextScaleCTM(k, 1, -1); CGRect r = CGRectMake(0, -s.h, s.w, s.h); if (!p.repeatX && !p.repeatY) CGContextDrawImage(k, r, i); else CGContextDrawTiledImage(k, r, i); CGImageRelease(i); return; }
        if (p.stops.empty()) return; std::vector<CGFloat> v, l; for (auto& s : p.stops) { l.push_back(s.first); v.insert(v.end(), {s.second.r, s.second.g, s.second.b, s.second.a * al}); } CGGradientRef g = CGGradientCreateWithColorComponents(srgb(), v.data(), l.data(), l.size()); CGGradientDrawingOptions o = kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation;
        if (p.kind == Paint2::Linear) CGContextDrawLinearGradient(k, g, CGPointMake(p.g[0], p.g[1]), CGPointMake(p.g[2], p.g[3]), o); else if (p.kind == Paint2::Radial) CGContextDrawRadialGradient(k, g, CGPointMake(p.g[0], p.g[1]), std::max(0.f, p.g[2]), CGPointMake(p.g[3], p.g[4]), std::max(0.f, p.g[5]), o);
#ifndef W2N_OPAL
        else CGContextDrawConicGradient(k, g, CGPointMake(p.g[1], p.g[2]), p.g[0]);
#endif
        CGGradientRelease(g);
    }
    void fill(const Path2& p, bool eo, const Paint2& k, const Draw2& d) override {
        paint(d, k.kind == Paint2::Solid, [&](CGContextRef t) { path(t, p); if (p.empty()) return; if (k.kind == Paint2::Solid) { color(t, k.color, d.alpha, false); if (eo) CGContextEOFillPath(t); else CGContextFillPath(t); } else { if (eo) CGContextEOClip(t); else CGContextClip(t); shade(t, k, d.alpha, d.smooth); } });
    }
    static void pen(CGContextRef t, const Stroke2& s) { CGContextSetLineWidth(t, s.width); CGContextSetMiterLimit(t, s.miter); CGContextSetLineCap(t, s.cap == 1 ? kCGLineCapRound : s.cap == 2 ? kCGLineCapSquare : kCGLineCapButt); CGContextSetLineJoin(t, s.join == 1 ? kCGLineJoinRound : s.join == 2 ? kCGLineJoinBevel : kCGLineJoinMiter); std::vector<CGFloat> q(s.dash.begin(), s.dash.end()); CGContextSetLineDash(t, s.dashOffset, q.data(), q.size()); }
    void stroke(const Path2& p, const Stroke2& s, const Paint2& k, const Draw2& d) override {
        paint(d, k.kind == Paint2::Solid, [&](CGContextRef t) { if (p.empty()) return; path(t, p); pen(t, s); if (k.kind == Paint2::Solid) { color(t, k.color, d.alpha, true); CGContextStrokePath(t); } else { CGContextReplacePathWithStrokedPath(t); CGContextClip(t); shade(t, k, d.alpha, d.smooth); } });
    }
#ifndef W2N_OPAL
    static CTLineRef line(const std::string& t, const Font2& f) {
        CTFontRef k = (__bridge CTFontRef)font(f.family, f.size, f.weight, f.italic); CFStringRef s = CFStringCreateWithBytes(nullptr, (const UInt8*)t.data(), t.size(), kCFStringEncodingUTF8, false); if (!s) s = CFSTR(""); CGFloat sp = f.spacing; CFNumberRef n = CFNumberCreate(nullptr, kCFNumberCGFloatType, &sp);
        const void* ks[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName, kCTKernAttributeName}; const void* vs[] = {k, kCFBooleanTrue, n}; CFDictionaryRef a = CFDictionaryCreate(nullptr, ks, vs, f.spacing ? 3 : 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); CFAttributedStringRef q = CFAttributedStringCreate(nullptr, s, a); CTLineRef l = CTLineCreateWithAttributedString(q); CFRelease(q); CFRelease(a); CFRelease(n); CFRelease(s); return l;
    }
    void text(const std::string& s, float x, float y, const Font2& f, const Paint2& k, const Draw2& d, const Stroke2* o) override {
        paint(d, k.kind == Paint2::Solid, [&](CGContextRef t) { CTLineRef l = line(s, f); CGContextSetTextMatrix(t, CGAffineTransformMakeScale(1, -1)); CGContextSetTextPosition(t, x, y); if (o) pen(t, *o); if (k.kind == Paint2::Solid) { color(t, k.color, d.alpha, o != nullptr); CGContextSetTextDrawingMode(t, o ? kCGTextStroke : kCGTextFill); CTLineDraw(l, t); } else { CGContextSetTextDrawingMode(t, o ? kCGTextStrokeClip : kCGTextClip); if (o) color(t, {0, 0, 0, 0}, 0, true); CTLineDraw(l, t); shade(t, k, d.alpha, d.smooth); } CFRelease(l); });
    }
    TextM measure(const std::string& s, const Font2& f) override {
        CTLineRef l = line(s, f); CGFloat a = 0, b = 0, g = 0; double W = CTLineGetTypographicBounds(l, &a, &b, &g); CGRect r = CTLineGetBoundsWithOptions(l, kCTLineBoundsUseGlyphPathBounds); CFRelease(l); CTFontRef k = (__bridge CTFontRef)font(f.family, f.size, f.weight, f.italic); a = CTFontGetAscent(k); b = CTFontGetDescent(k); if (CGRectIsNull(r)) r = CGRectZero; return {(float)W, (float)a, (float)b, (float)-r.origin.x, (float)(r.origin.x + r.size.width), (float)(r.origin.y + r.size.height), (float)-r.origin.y};
    }
#else
    void text(const std::string&, float, float, const Font2&, const Paint2&, const Draw2&, const Stroke2*) override {} TextM measure(const std::string& s, const Font2& f) override { return {(float)s.size() * f.size * .55f, f.size, f.size * .2f}; }
#endif
    void image(Surface2D& o, const float r[4], const float q[4], const Draw2& d) override {
        auto& s = (CgSurface&)o; if (r[2] <= 0 || r[3] <= 0) return; CGImageRef i = s.snapshot(); if (!i) return; paint(d, true, [&](CGContextRef t) { CGContextSetAlpha(t, d.alpha); CGContextSetInterpolationQuality(t, d.smooth ? kCGInterpolationDefault : kCGInterpolationNone); bool part = r[0] > 0 || r[1] > 0 || r[2] < s.w || r[3] < s.h; if (part) CGContextClipToRect(t, CGRectMake(q[0], q[1], q[2], q[3])); CGFloat kx = q[2] / r[2], ky = q[3] / r[3]; CGContextTranslateCTM(t, q[0] - r[0] * kx, q[1] - r[1] * ky + s.h * ky); CGContextScaleCTM(t, 1, -1); CGContextDrawImage(t, CGRectMake(0, 0, s.w * kx, s.h * ky), i); }); CGImageRelease(i);
    }
    void clear(const Path2& p, const Mat& m) override { CGContextSaveGState(c); CGContextSetBlendMode(c, kCGBlendModeClear); CGContextConcatCTM(c, at(m)); path(c, p); CGContextFillPath(c); CGContextRestoreGState(c); }
    void read(int x, int y, int W, int H, uint8_t* o) override { CGContextFlush(c); auto* p = (const uint8_t*)CGBitmapContextGetData(c); size_t st = CGBitmapContextGetBytesPerRow(c); for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) { uint8_t* q = o + ((size_t)j * W + i) * 4; int X = x + i, Y = y + j; if (X < 0 || Y < 0 || X >= w || Y >= h) { memset(q, 0, 4); continue; } const uint8_t* v = p + Y * st + X * 4; unsigned a = v[3]; if (!a) { memset(q, 0, 4); continue; } if (a == 255) { q[0] = v[2]; q[1] = v[1]; q[2] = v[0]; q[3] = 255; continue; } for (int k = 0; k < 3; k++) q[k] = (uint8_t)std::min(255u, (v[2 - k] * 255u + a / 2) / a); q[3] = (uint8_t)a; } }
    void write(int x, int y, int W, int H, const uint8_t* i0) override { CGContextFlush(c); auto* p = (uint8_t*)CGBitmapContextGetData(c); size_t st = CGBitmapContextGetBytesPerRow(c); for (int j = 0; j < H; j++) { const uint8_t* q = i0 + (size_t)j * W * 4; uint8_t* v = p + (y + j) * st + x * 4; for (int i = 0; i < W; i++, q += 4, v += 4) { unsigned a = q[3]; if (a == 255) { v[0] = q[2]; v[1] = q[1]; v[2] = q[0]; v[3] = 255; } else { v[0] = (uint8_t)((q[2] * a + 127) / 255); v[1] = (uint8_t)((q[1] * a + 127) / 255); v[2] = (uint8_t)((q[0] * a + 127) / 255); v[3] = (uint8_t)a; } } } }
    void flush() override { CGContextFlush(c); }
};
std::shared_ptr<Surface2D> makeSurface(int w, int h) { if (w <= 0 || h <= 0 || w > 16384 || h > 16384) return nullptr; auto s = std::make_shared<CgSurface>(w, h); return s->c ? s : nullptr; }
CGImageRef surfaceImage(Surface2D& s) { return ((CgSurface&)s).snapshot(); }

#ifndef W2N_OPAL
std::shared_ptr<Surface2D> decodeSurface(const Blob& b) {
    CFDataRef d = CFDataCreate(nullptr, b.data, b.size); CGImageSourceRef q = CGImageSourceCreateWithData(d, nullptr); CFRelease(d); if (!q) return nullptr; CGImageRef i = CGImageSourceCreateImageAtIndex(q, 0, nullptr); CFRelease(q); if (!i) return nullptr;
    auto s = std::make_shared<CgSurface>((int)CGImageGetWidth(i), (int)CGImageGetHeight(i)); if (s->c) s->whole(i); CGImageRelease(i); return s->c ? s : nullptr;
}
// MP3, AAC, ALAC, FLAC, CAF…: se leen desde la memoria y se convierten a float.
bool decodeAudio(const uint8_t* p, size_t n, AudioData& o) {
    struct M { const uint8_t* p; size_t n; } m{p, n}; AudioFileID f = nullptr; if (AudioFileOpenWithCallbacks(&m, [](void* c, SInt64 at, UInt32 want, void* buf, UInt32* got) -> OSStatus { auto* q = (M*)c; size_t k = at < 0 || (size_t)at >= q->n ? 0 : std::min<size_t>(want, q->n - at); memcpy(buf, q->p + at, k); *got = (UInt32)k; return noErr; }, nullptr, [](void* c) -> SInt64 { return ((M*)c)->n; }, nullptr, 0, &f)) return false;
    ExtAudioFileRef x = nullptr; if (ExtAudioFileWrapAudioFileID(f, false, &x)) { AudioFileClose(f); return false; } AudioStreamBasicDescription in{}, out{}; UInt32 z = sizeof in; ExtAudioFileGetProperty(x, kExtAudioFileProperty_FileDataFormat, &z, &in); UInt32 ch = in.mChannelsPerFrame; out.mSampleRate = in.mSampleRate; out.mFormatID = kAudioFormatLinearPCM; out.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked; out.mBitsPerChannel = 32; out.mChannelsPerFrame = ch; out.mFramesPerPacket = 1; out.mBytesPerFrame = out.mBytesPerPacket = 4 * ch; bool ok = ch > 0 && ch <= 32 && !ExtAudioFileSetProperty(x, kExtAudioFileProperty_ClientDataFormat, sizeof out, &out);
    o.rate = (int)in.mSampleRate; o.ch.assign(ok ? ch : 0, {}); std::vector<float> b(8192 * std::max<UInt32>(1, ch)); while (ok) { UInt32 k = 8192; AudioBufferList l; l.mNumberBuffers = 1; l.mBuffers[0] = {ch, (UInt32)(b.size() * 4), b.data()}; if (ExtAudioFileRead(x, &k, &l)) { ok = false; break; } if (!k) break; for (UInt32 c = 0; c < ch; c++) for (UInt32 i = 0; i < k; i++) o.ch[c].push_back(b[i * ch + c]); } ExtAudioFileDispose(x); AudioFileClose(f); return ok && !o.ch[0].empty();
}
// WebGL: el resultado se copia a un IOSurface que la capa muestra sin pasar por la memoria principal.
class AppleGl : public GlContext {
public:
    std::function<CALayer*(ViewId)> layer; struct Buf { IOSurfaceRef s = nullptr; GLuint tex = 0; }; struct View { Buf b[3]; int w = 0, h = 0, i = 0; }; std::map<ViewId, View> views; GLuint fbo[2] = {};
#if W2N_MAC
    CGLContextObj ctx = nullptr; static constexpr GLenum target = GL_TEXTURE_RECTANGLE;
    AppleGl() { CGLPixelFormatAttribute a[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core, kCGLPFAAccelerated, kCGLPFAAllowOfflineRenderers, (CGLPixelFormatAttribute)0}; CGLPixelFormatObj f = nullptr; GLint n = 0; if (CGLChoosePixelFormat(a, &f, &n) || !f) { a[1] = (CGLPixelFormatAttribute)kCGLOGLPVersion_3_2_Core; a[2] = (CGLPixelFormatAttribute)0; CGLChoosePixelFormat(a, &f, &n); } if (f) { CGLCreateContext(f, nullptr, &ctx); CGLDestroyPixelFormat(f); } }
    bool current() override { return ctx && (CGLGetCurrentContext() == ctx || !CGLSetCurrentContext(ctx)); } bool es() const override { return false; } bool bind(IOSurfaceRef s, int w, int h) { return !CGLTexImageIOSurface2D(ctx, target, GL_RGBA8, w, h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, s, 0); }
    void end() { if (CGLGetCurrentContext() == ctx) CGLSetCurrentContext(nullptr); if (ctx) CGLReleaseContext(ctx); }
#else
    EAGLContext* ctx = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES3]; static constexpr GLenum target = GL_TEXTURE_2D;
    bool current() override { return ctx && (EAGLContext.currentContext == ctx || [EAGLContext setCurrentContext:ctx]); } bool es() const override { return true; } 
#if TARGET_OS_SIMULATOR  // el SDK del simulador no declara texImageIOSurface: present() devuelve false y el núcleo copia la imagen a una Surface2D
    bool bind(IOSurfaceRef, int, int) { return false; }
#else
    bool bind(IOSurfaceRef s, int w, int h) { return [ctx texImageIOSurface:s target:target internalFormat:GL_RGBA width:w height:h format:GL_BGRA_EXT type:GL_UNSIGNED_BYTE plane:0]; }
#endif
    void end() { if (EAGLContext.currentContext == ctx) [EAGLContext setCurrentContext:nil]; }
#endif
    void drop(View& v) { for (auto& b : v.b) { if (b.tex) glDeleteTextures(1, &b.tex); if (b.s) CFRelease(b.s); b = {}; } }
    ~AppleGl() override { if (current()) for (auto& v : views) drop(v.second); end(); }
    void* proc(const char* n) override { return dlsym(RTLD_DEFAULT, n); }
    bool present(ViewId vid, unsigned tex, int w, int h, bool opaque) override {
#if TARGET_OS_SIMULATOR
        return false;
#endif
        CALayer* l = layer(vid); if (!l) { auto it = views.find(vid); if (it != views.end()) { drop(it->second); views.erase(it); } return false; } View& v = views[vid]; GLint dr = 0, rd = 0, tb = 0; glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &dr); glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &rd); glGetIntegerv(target == GL_TEXTURE_2D ? GL_TEXTURE_BINDING_2D : 0x84F6, &tb); if (!fbo[0]) glGenFramebuffers(2, fbo); bool sc = glIsEnabled(GL_SCISSOR_TEST); if (sc) glDisable(GL_SCISSOR_TEST);
        if (v.w != w || v.h != h) { drop(v); v.w = w; v.h = h; } v.i = (v.i + 1) % 3; Buf& b = v.b[v.i]; bool ok = true; if (!b.s) { NSDictionary* p = @{(__bridge NSString*)kIOSurfaceWidth: @(w), (__bridge NSString*)kIOSurfaceHeight: @(h), (__bridge NSString*)kIOSurfaceBytesPerElement: @4, (__bridge NSString*)kIOSurfacePixelFormat: @((uint32_t)'BGRA')}; b.s = IOSurfaceCreate((__bridge CFDictionaryRef)p); glGenTextures(1, &b.tex); glBindTexture(target, b.tex); ok = b.s && bind(b.s, w, h); }
        if (ok) { glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[0]); glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo[1]); glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, target, b.tex, 0); ok = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE; if (ok) { glBlitFramebuffer(0, 0, w, h, 0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST); glFlush(); [CATransaction begin]; [CATransaction setDisableActions:YES]; l.opaque = opaque; l.contents = (__bridge id)b.s; [CATransaction commit]; } }  // la capa espera la primera fila arriba
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)dr); glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)rd); glBindTexture(target, (GLuint)tb); if (sc) glEnable(GL_SCISSOR_TEST); return ok;
    }
};
std::unique_ptr<GlContext> makeGl(std::function<CALayer*(ViewId)> layer) { auto g = std::make_unique<AppleGl>(); g->layer = std::move(layer); if (!g->current()) return nullptr; return g; }
#endif
}  // namespace w2n::apple
