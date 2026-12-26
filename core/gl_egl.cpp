// Web2Native — contexto de OpenGL ES 3 con EGL: Android y pruebas en Linux.
#if defined(__ANDROID__) || defined(W2N_EGL)
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include "headless.h"
namespace w2n {
class EglCtx : public GlContext {
public:
    EGLDisplay d = EGL_NO_DISPLAY; EGLContext c = EGL_NO_CONTEXT; EGLSurface s = EGL_NO_SURFACE; EGLConfig cfg = nullptr;
    GlWindow window; struct Win { void* w = nullptr; EGLSurface s = EGL_NO_SURFACE; }; std::map<ViewId, Win> wins; GLuint fbo = 0;
    // Copia la textura a la ventana de la vista sin pasar por la memoria principal.
    bool present(ViewId v, unsigned tex, int w, int h, bool opaque) override {
        if (!window || !v) return false; void* n = window(v, w, h, opaque); Win& q = wins[v]; if (q.w != n) { if (q.s != EGL_NO_SURFACE) { current(); eglDestroySurface(d, q.s); } q.s = n ? eglCreateWindowSurface(d, cfg, (EGLNativeWindowType)n, nullptr) : EGL_NO_SURFACE; q.w = n; } if (q.s == EGL_NO_SURFACE || !eglMakeCurrent(d, q.s, q.s, c)) { current(); return false; }
        eglSwapInterval(d, 0); static auto P = [](const char* k) { return eglGetProcAddress(k); }; auto get = (void (*)(GLenum, GLint*))P("glGetIntegerv"); auto gen = (void (*)(GLsizei, GLuint*))P("glGenFramebuffers"); auto bind = (void (*)(GLenum, GLuint))P("glBindFramebuffer"); auto att = (void (*)(GLenum, GLenum, GLenum, GLuint, GLint))P("glFramebufferTexture2D"); auto blit = (void (*)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))P("glBlitFramebuffer"); auto isOn = (GLboolean(*)(GLenum))P("glIsEnabled"); auto on = (void (*)(GLenum))P("glEnable"); auto off = (void (*)(GLenum))P("glDisable");
        GLint dr = 0, rd = 0; get(GL_DRAW_FRAMEBUFFER_BINDING, &dr); get(GL_READ_FRAMEBUFFER_BINDING, &rd); bool sc = isOn(GL_SCISSOR_TEST); if (sc) off(GL_SCISSOR_TEST); if (!fbo) gen(1, &fbo); bind(GL_READ_FRAMEBUFFER, fbo); att(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0); bind(GL_DRAW_FRAMEBUFFER, 0); blit(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST); bool ok = eglSwapBuffers(d, q.s); att(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0); bind(GL_DRAW_FRAMEBUFFER, (GLuint)dr); bind(GL_READ_FRAMEBUFFER, (GLuint)rd); if (sc) on(GL_SCISSOR_TEST); eglMakeCurrent(d, s, s, c); return ok;
    }
    explicit EglCtx(GlWindow w) : window(std::move(w)) {
        d = eglGetDisplay(EGL_DEFAULT_DISPLAY); if (d == EGL_NO_DISPLAY || !eglInitialize(d, nullptr, nullptr)) { d = EGL_NO_DISPLAY; auto f = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT"); if (f) d = f(0x31DD, EGL_DEFAULT_DISPLAY, nullptr); if (d == EGL_NO_DISPLAY || !eglInitialize(d, nullptr, nullptr)) { d = EGL_NO_DISPLAY; return; } }
        eglBindAPI(EGL_OPENGL_ES_API); EGLint a[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT | EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, 0x40, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE}, n = 0; if (!eglChooseConfig(d, a, &cfg, 1, &n) || !n) { a[1] = EGL_PBUFFER_BIT; if (!eglChooseConfig(d, a, &cfg, 1, &n) || !n) return; } EGLint v[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}; c = eglCreateContext(d, cfg, EGL_NO_CONTEXT, v); EGLint p[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE}; s = eglCreatePbufferSurface(d, cfg, p);
    }
    ~EglCtx() override { if (d == EGL_NO_DISPLAY) return; eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); for (auto& w : wins) if (w.second.s != EGL_NO_SURFACE) eglDestroySurface(d, w.second.s); if (s != EGL_NO_SURFACE) eglDestroySurface(d, s); if (c != EGL_NO_CONTEXT) eglDestroyContext(d, c); }
    bool current() override { return c != EGL_NO_CONTEXT && (eglGetCurrentContext() == c || eglMakeCurrent(d, s, s, c)); } void* proc(const char* n) override { return (void*)eglGetProcAddress(n); } bool es() const override { return true; }
};
std::unique_ptr<GlContext> eglContext(GlWindow w) { auto c = std::make_unique<EglCtx>(std::move(w)); if (!c->current()) return nullptr; return c; }
}  // namespace w2n
#else
#include "headless.h"
namespace w2n { std::unique_ptr<GlContext> eglContext(GlWindow) { return nullptr; } }
#endif
