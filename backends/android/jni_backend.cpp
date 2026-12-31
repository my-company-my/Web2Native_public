// Web2Native — puente JNI de Android. Toda la interfaz pasa por un solo método de Java: byte[] W2NHost.call(int op, int id, byte[] datos).
#include <jni.h>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include "../../core/effects.h"
#include "../../core/app.h"
#include "../../core/audio.h"
#include "../../core/headless.h"
#include "../../core/webhost.h"
#ifdef __ANDROID__
#include <android/native_window_jni.h>
#endif
using namespace w2n;
static JavaVM* gVm; static jmethodID gCall, gWake;
static JNIEnv* env() { JNIEnv* e = nullptr; if (gVm->GetEnv((void**)&e, JNI_VERSION_1_6) != JNI_OK) {
#ifdef __ANDROID__
    gVm->AttachCurrentThread(&e, nullptr);
#else
    gVm->AttachCurrentThread((void**)&e, nullptr);
#endif
} return e; }
// El orden de esta lista debe coincidir con las constantes de W2NHost.java.
enum Op { OpEnv, OpCreate, OpDestroy, OpChildren, OpFrame, OpStyle, OpText, OpControl, OpImage, OpTable, OpContent, OpScrollTo, OpFocus, OpMeasureText, OpMeasureControl, OpMeasureTable, OpImageSize, OpHitText, OpResolve, OpFont, OpFrameReq, OpTimer, OpTitle, OpWindow, OpMenu, OpAlert, OpDialog, OpNotify, OpClipGet, OpClipSet, OpUrl, OpOpen, OpDataDir, OpLog, OpPaint, OpPaintRead, OpPaintMeasure, OpPaintDecode, OpCanvas, OpGlView, OpAudioDecode, OpColor, OpSystem, OpMediaFrame, OpFlushed, OpSelection };

struct W {  // escritor (little endian)
    std::string o; void raw(const void* p, size_t n) { o.append((const char*)p, n); } W& i(int32_t v) { raw(&v, 4); return *this; } W& f(float v) { raw(&v, 4); return *this; } W& b(bool v) { o += (char)v; return *this; } W& s(const std::string& v) { i((int)v.size()); o += v; return *this; }
    W& c(const Color& k) { i(k.kind == Color::System ? (int)k.sys : 0); return i((int)((uint32_t)k.a << 24 | k.r << 16 | k.g << 8 | k.b)); } W& x(const std::string& v) { o += v; return *this; } W& ss(const std::vector<std::string>& v) { i((int)v.size()); for (auto& x : v) s(x); return *this; }
};
struct R {  // lector con límites
    std::string d; size_t p = 0; template <class T> T get() { T v{}; if (p + sizeof(T) <= d.size()) memcpy(&v, d.data() + p, sizeof(T)); p += sizeof(T); return v; } int i() { return get<int32_t>(); } float f() { return get<float>(); } std::string s() { int n = i(); if (n < 0 || p + n > d.size()) return ""; std::string r = d.substr(p, n); p += n; return r; }
};
static void shadows(W& w, const std::vector<Shadow>& l) { w.i((int)l.size()); for (auto& h : l) w.f(h.x).f(h.y).f(h.blur).f(h.spread).c(h.color).b(h.inset); }
static void stages(W& w, const std::vector<Filter>& f) { auto l = filterStages(f); w.i((int)l.size()); for (auto& s : l) { w.i(s.color ? 0 : s.blur > 0 ? 1 : 2); if (s.color) for (float v : s.m) w.f(v); else if (s.blur > 0) w.f(s.blur); else shadows(w, {s.drop}); } }
static void text(W& w, const TextContent& t) {
    w.i((int)t.align).f(t.lineHeight).b(t.wrap).b(t.ellipsis).b(t.breakAnywhere).b(t.selectable).b(t.editable).s(t.hint).c(t.hintColor).f(t.indent).c(t.selBack); w.i((int)t.paras.size()); for (auto& p : t.paras) w.f(p.before).f(p.left).f(p.first).f(p.line).i((int)p.align); w.i((int)t.attachments.size()); for (auto& a : t.attachments) w.f(a.w).f(a.h).f(a.baseline); w.i((int)t.runs.size());
    for (auto& r : t.runs) w.s(r.text).ss(r.family).f(r.size).i(r.weight).b(r.italic).c(r.color).c(r.background).i(r.deco).f(r.letterSpacing).f(r.rise).i(r.attachment), shadows(w, r.shadow);
}
static void control(W& w, const ControlState& c) {
    w.i((int)c.kind).s(c.text).s(c.placeholder).s(c.type).b(c.enabled).b(c.checked).b(c.native).b(c.readOnly).b(c.primary).ss(c.options); for (bool b : c.optionDisabled) w.b(b); w.i(c.selected).f(c.value).f(c.min).f(c.max).f(c.step).b(c.indeterminate).i(c.rows).i(c.cols).ss(c.family).f(c.fontSize).i(c.weight).b(c.italic).c(c.color).c(c.placeholderColor).c(c.tint).i((int)c.align).b(c.dark).f(c.lineHeight);
}
static void table(W& w, const TableData& t) { w.ss(t.header).i((int)t.rows.size()); for (auto& r : t.rows) w.ss(r); }

// Dibujo 2D: las órdenes de todas las superficies van a un solo búfer, en orden, y Painter.java las ejecuta con android.graphics.Canvas.
struct PaintQueue { std::function<std::string(int, int, const std::string&)> call; W q; int cur = 0, next = 1; std::unordered_map<std::string, TextM> metrics; void run() { if (q.o.empty()) return; std::string d; d.swap(q.o); cur = 0; call(OpPaint, 0, d); } };
class DroidSurface : public Surface2D {
public:
    std::shared_ptr<PaintQueue> Q; int id; DroidSurface(std::shared_ptr<PaintQueue> q, int W, int H, bool make = true) : Q(std::move(q)) { w = W; h = H; id = Q->next++; if (make) Q->q.b(0).i(id).i(w).i(h); } ~DroidSurface() override { op(1).i(id); if (Q->cur == id) Q->cur = 0; }
    W& op(int c) { Q->q.o += (char)c; return Q->q; } W& on(int c) { if (Q->q.o.size() > 1 << 20) Q->run(); if (Q->cur != id) { op(2).i(id); Q->cur = id; } return op(c); }
    static uint32_t argb(const Rgba& c) { auto k = [](float v) { return (uint32_t)std::lround(std::min(1.f, std::max(0.f, v)) * 255); }; return k(c.a) << 24 | k(c.r) << 16 | k(c.g) << 8 | k(c.b); } static void mat(W& o, const Mat& m) { o.f(m.a).f(m.b).f(m.c).f(m.d).f(m.e).f(m.f); }
    static void path(W& o, const Path2& p, bool eo) { o.b(eo).i((int)p.v.size()); o.raw(p.v.data(), p.v.size()); o.raw(p.p.data(), p.p.size() * 4); } static void draw(W& o, const Draw2& d) { mat(o, d.m); o.f(d.alpha); o.o += (char)d.blend; o.b(d.smooth).i((int)argb(d.shadow)).f(d.sx).f(d.sy).f(d.blur); }
    static void paint(W& o, const Paint2& p) { o.o += (char)p.kind; if (p.kind == Paint2::Solid) { o.i((int)argb(p.color)); return; } if (p.kind == Paint2::Pattern) { o.i(p.image ? ((DroidSurface&)*p.image).id : 0).b(p.repeatX).b(p.repeatY); mat(o, p.m); return; } for (float v : p.g) o.f(v); o.i((int)p.stops.size()); for (auto& s : p.stops) o.f(s.first).i((int)argb(s.second)); mat(o, p.m); }
    static void pen(W& o, const Stroke2& s) { o.f(s.width).f(s.miter).f(s.dashOffset); o.o += (char)s.cap; o.o += (char)s.join; o.i((int)s.dash.size()); for (float v : s.dash) o.f(v); } static void font(W& o, const Font2& f) { o.ss(f.family).f(f.size).i(f.weight).b(f.italic).f(f.spacing); }
    void save() override { on(3); } void restore() override { on(4); } void clip(const Path2& p, bool eo, const Mat& m) override { W& o = on(5); path(o, p, eo); mat(o, m); } void fill(const Path2& p, bool eo, const Paint2& c, const Draw2& d) override { W& o = on(6); draw(o, d); paint(o, c); path(o, p, eo); } void stroke(const Path2& p, const Stroke2& s, const Paint2& c, const Draw2& d) override { W& o = on(7); draw(o, d); paint(o, c); pen(o, s); path(o, p, false); }
    void text(const std::string& t, float x, float y, const Font2& f, const Paint2& c, const Draw2& d, const Stroke2* l) override { W& o = on(8); draw(o, d); paint(o, c); font(o, f); o.s(t).f(x).f(y).b(l); if (l) pen(o, *l); } void image(Surface2D& s, const float a[4], const float b[4], const Draw2& d) override { W& o = on(9); draw(o, d); o.i(((DroidSurface&)s).id); for (int i = 0; i < 4; i++) o.f(a[i]); for (int i = 0; i < 4; i++) o.f(b[i]); } void clear(const Path2& p, const Mat& m) override { W& o = on(10); path(o, p, false); mat(o, m); }
    TextM measure(const std::string& t, const Font2& f) override { W k; font(k, f); k.s(t); auto it = Q->metrics.find(k.o); if (it != Q->metrics.end()) return it->second; R r{Q->call(OpPaintMeasure, 0, k.o)}; TextM m; for (float* v : {&m.w, &m.ascent, &m.descent, &m.left, &m.right, &m.top, &m.bottom}) *v = r.f(); if (Q->metrics.size() > 4096) Q->metrics.clear(); return Q->metrics[k.o] = m; }
    void read(int x, int y, int W2, int H, uint8_t* o) override { Q->run(); std::string d = Q->call(OpPaintRead, id, W().i(x).i(y).i(W2).i(H).o); if (d.size() == (size_t)W2 * H * 4) memcpy(o, d.data(), d.size()); }
    void write(int x, int y, int W2, int H, const uint8_t* i) override { W& o = on(11).i(x).i(y).i(W2).i(H); size_t n = (size_t)W2 * H * 4, at = o.o.size(); o.o.resize(at + n); auto* q = (uint8_t*)o.o.data() + at; for (size_t k = 0; k < n; k += 4) { uint32_t a = i[k + 3]; if (a == 255) { memcpy(q + k, i + k, 4); continue; } for (int c = 0; c < 3; c++) q[k + c] = (uint8_t)((i[k + c] * a + 127) / 255); q[k + 3] = (uint8_t)a; } } void flush() override { Q->run(); }
};

// Respuestas de los servicios del sistema. Sys.java las envía desde cualquier hilo; el número de sesión es único en el proceso.
static std::mutex gSysM; static std::unordered_map<int, SysReply> gSys;
class DroidBackend : public Backend {
public:
    bool system(uint32_t id, const std::string& op, const std::string& json, std::string data, const SysReply& r) override { if (op == ".close") { std::lock_guard<std::mutex> l(gSysM); gSys.erase((int)id); } else if (r) { std::lock_guard<std::mutex> l(gSysM); gSys[(int)id] = r; } return ask(OpSystem, (int)id, W().s(op).s(json).x(data)).i() != 0; }
    std::shared_ptr<Surface2D> mediaFrame(uint32_t id) override { paint->run(); auto s = std::make_shared<DroidSurface>(paint, 0, 0, false); R r = ask(OpMediaFrame, (int)id, W().i(s->id)); s->w = r.i(); s->h = r.i(); return s->w > 0 ? s : nullptr; }
    jobject host; std::unique_ptr<Engine> engine;
    std::string call(int op, int id, const std::string& d = "") { JNIEnv* e = env(); jbyteArray a = e->NewByteArray((jsize)d.size()); e->SetByteArrayRegion(a, 0, (jsize)d.size(), (const jbyte*)d.data()); auto r = (jbyteArray)e->CallObjectMethod(host, gCall, op, id, a); e->DeleteLocalRef(a); std::string o; if (e->ExceptionCheck()) { e->ExceptionDescribe(); e->ExceptionClear(); return o; } if (r) { o.resize(e->GetArrayLength(r)); e->GetByteArrayRegion(r, 0, (jsize)o.size(), (jbyte*)o.data()); e->DeleteLocalRef(r); } return o; }
    R ask(int op, int id, const W& w) { return R{call(op, id, w.o)}; }
    std::shared_ptr<PaintQueue> paint = std::make_shared<PaintQueue>(); std::map<ViewId, void*> windows; DroidBackend() { paint->call = [this](int o, int i, const std::string& d) { return call(o, i, d); }; } ~DroidBackend() override { engine.reset(); paint->call = [](int, int, const std::string&) { return std::string(); }; }
    std::shared_ptr<Surface2D> createSurface(int w, int h) override { return w > 0 && h > 0 ? std::make_shared<DroidSurface>(paint, w, h) : nullptr; }
    std::shared_ptr<Surface2D> decodeImage(const Blob& b) override { auto s = std::make_shared<DroidSurface>(paint, 0, 0, false); R r{call(OpPaintDecode, s->id, std::string((const char*)b.data, b.size))}; s->w = r.i(); s->h = r.i(); return s->w > 0 ? s : nullptr; }
    void setSurface(ViewId i, std::shared_ptr<Surface2D> s) override { paint->run(); call(OpCanvas, i, W().i(s ? ((DroidSurface&)*s).id : 0).o); }
    std::unique_ptr<GlContext> createGl() override { return eglContext([this](ViewId v, int w, int h, bool op) -> void* { call(OpGlView, v, W().i(w).i(h).b(op).o); auto it = windows.find(v); return it == windows.end() ? nullptr : it->second; }); }
    bool decodeAudio(const uint8_t* p, size_t n, AudioData& o) override { R r{call(OpAudioDecode, 0, std::string((const char*)p, n))}; o.rate = r.i(); int c = r.i(); if (o.rate <= 0 || c <= 0 || c > 32) return false; size_t f = (r.d.size() - 8) / 4 / c; o.ch.assign(c, std::vector<float>(f)); for (size_t i = 0; i < f; i++) for (int k = 0; k < c; k++) o.ch[k][i] = r.f(); return f > 0; }
    std::function<void(std::string, bool)> colorCb; void pickColor(ViewId i, const std::string& h, std::function<void(std::string, bool)> cb) override { colorCb = std::move(cb); call(OpColor, i, W().s(h).o); }
    Env environment() override { R r = ask(OpEnv, 0, {}); Env e = platformEnv(Platform::Android); e.width = r.f(); e.height = r.f(); e.scale = r.f(); e.systemFontSize = r.f(); e.dark = r.i(); e.reducedMotion = r.i(); setSystemLanguage(r.s()); return e; }
    void createView(ViewId i, ViewKind k) override { call(OpCreate, i, W().i((int)k).o); } void destroyView(ViewId i) override { call(OpDestroy, i); }
    void setChildren(ViewId i, const std::vector<ViewId>& k) override { W w; w.i((int)k.size()); for (auto c : k) w.i((int)c); call(OpChildren, i, w.o); }
    void setFrame(ViewId i, Rect f, const float in[4]) override { call(OpFrame, i, W().f(f.x).f(f.y).f(f.w).f(f.h).f(in[0]).f(in[1]).f(in[2]).f(in[3]).o); }
    void didFlush() override { W w; call(OpFlushed, 0, w.o); }
    void setStyle(ViewId i, const ViewStyle& s) override {
        W w; w.c(s.background).i((int)s.gradient.size()); for (auto& g : s.gradient) { w.f(g.angle).b(g.radial).i((int)g.stops.size()); for (auto& t : g.stops) w.c(t.color).f(t.pos); } for (int k = 0; k < 4; k++) w.f(s.borderWidth[k]).i((int)s.borderStyle[k]).c(s.borderColor[k]).f(s.radius[k]);
        w.i((int)s.shadow.size()); for (auto& h : s.shadow) w.f(h.x).f(h.y).f(h.blur).f(h.spread).c(h.color).b(h.inset); w.f(s.opacity); for (float m : s.transform) w.f(m); w.b(s.clip).b(s.visible).b(s.hitTest).i((int)s.fit).b(s.scrollX).b(s.scrollY).b(s.pixelated).i((int)s.clipPoly.size()); for (float q : s.clipPoly) w.f(q); w.s(s.label).s(s.role); stages(w, s.filter); stages(w, s.backdrop); w.i((int)s.blend).b(s.isolate); call(OpStyle, i, w.o);
    }
    void setText(ViewId i, const TextContent& t) override { W w; text(w, t); call(OpText, i, w.o); } void setControl(ViewId i, const ControlState& c) override { W w; control(w, c); call(OpControl, i, w.o); } void setTable(ViewId i, const TableData& t) override { W w; table(w, t); call(OpTable, i, w.o); }
    void setImage(ViewId i, const std::string& key, const Blob& b) override { W w; w.s(key); w.raw(b.data, b.size); call(OpImage, i, w.o); } void setContentSize(ViewId i, float a, float b) override { call(OpContent, i, W().f(a).f(b).o); } void scrollTo(ViewId i, float x, float y, bool an) override { call(OpScrollTo, i, W().f(x).f(y).b(an).o); } void focus(ViewId i, bool on) override { call(OpFocus, i, W().b(on).o); } void setSelection(ViewId i, int a, int b) override { call(OpSelection, i, W().i(a).i(b).o); }
    TextMetrics measureText(const TextContent& t, float mw) override { W w; w.f(mw); text(w, t); R r = ask(OpMeasureText, 0, w); TextMetrics m; m.w = r.f(); m.h = r.f(); m.firstBaseline = r.f(); m.lastBaseline = r.f(); m.attachments.resize(t.attachments.size()); for (auto& a : m.attachments) { a.x = r.f(); a.y = r.f(); a.w = r.f(); a.h = r.f(); } return m; }
    ControlSize size(R r) { ControlSize s; s.w = r.f(); s.h = r.f(); s.baseline = r.f(); return s; } ControlSize measureControl(const ControlState& c) override { W w; control(w, c); return size(ask(OpMeasureControl, 0, w)); } ControlSize measureTable(const TableData& t, float mw) override { W w; w.f(std::isfinite(mw) ? mw : -1); table(w, t); return size(ask(OpMeasureTable, 0, w)); }
    bool imageSize(const std::string& key, const Blob& b, float& x, float& y) override { W w; w.s(key); w.raw(b.data, b.size); R r = ask(OpImageSize, 0, w); x = r.f(); y = r.f(); return x > 0 && y > 0; }
    int hitText(ViewId i, float x, float y) override { return ask(OpHitText, i, W().f(x).f(y)).i(); } Color resolve(SysColor c) override { uint32_t v = (uint32_t)ask(OpResolve, 0, W().i((int)c)).i(); return Color::rgba(v >> 16 & 255, v >> 8 & 255, v & 255, v >> 24); }
    void registerFont(const FontFaceInfo& f, const Blob& b) override { W w; w.s(f.family).i(f.weight).b(f.italic); w.raw(b.data, b.size); call(OpFont, 0, w.o); }
    void requestFrame() override { call(OpFrameReq, 0); } void setTimer(uint32_t id, double ms) override { call(OpTimer, (int)id, W().f((float)ms).o); } void wake() override { JNIEnv* e = env(); e->CallVoidMethod(host, gWake); }  // llega desde otros hilos
    void setTitle(const std::string& t) override { call(OpTitle, 0, W().s(t).o); } void windowCommand(const std::string& c, float a, float b) override { call(OpWindow, 0, W().s(c).f(a).f(b).o); }
    void setMenu(const std::vector<MenuItem>& m) override { W w; std::function<void(const std::vector<MenuItem>&)> f = [&](auto& l) { w.i((int)l.size()); for (auto& i : l) { w.s(i.id).s(i.title).b(i.separator).b(i.enabled).b(i.checked); f(i.items); } }; f(m); call(OpMenu, 0, w.o); }
    int alert(const std::string& k, const std::string& m, std::string& in) override { R r = ask(OpAlert, 0, W().s(k).s(m).s(in)); int v = r.i(); in = r.s(); return v; }
    void fileDialog(const DialogRequest& r) override { call(OpDialog, (int)r.token, W().i((int)r.kind).s(r.title).s(r.name).ss(r.extensions).b(r.multiple).o); } void notify(const std::string& t, const std::string& b) override { call(OpNotify, 0, W().s(t).s(b).o); }
    std::string clipboardGet() override { return ask(OpClipGet, 0, {}).s(); } void clipboardSet(const std::string& s) override { call(OpClipSet, 0, W().s(s).o); } void openUrl(const std::string& u) override { call(OpUrl, 0, W().s(u).o); } void openWindow(const std::string& p, const std::string& t, float, float) override { call(OpOpen, 0, W().s(p).s(t).o); }
    std::string dataDir() override { return ask(OpDataDir, 0, {}).s(); } void log(const std::string& l, const std::string& m) override { call(OpLog, 0, W().s(l).s(m).o); }
};
static std::string js(JNIEnv* e, jstring s) { if (!s) return ""; auto b = (jbyteArray)e->CallObjectMethod(s, e->GetMethodID(e->GetObjectClass(s), "getBytes", "(Ljava/lang/String;)[B"), e->NewStringUTF("UTF-8")); std::string r(e->GetArrayLength(b), 0); e->GetByteArrayRegion(b, 0, (jsize)r.size(), (jbyte*)r.data()); return r; }  // UTF-8 real, no el modificado de JNI
#define J(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_web2native_W2NHost_##name
#define B(h) (*reinterpret_cast<DroidBackend*>(h))
JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void*) { gVm = vm; JNIEnv* e = env(); jclass c = e->FindClass("com/web2native/W2NHost"); if (!c) return JNI_ERR; gCall = e->GetMethodID(c, "call", "(II[B)[B"); gWake = e->GetMethodID(c, "wake", "()V"); return JNI_VERSION_1_6; }
// pack: contenido del .w2n; dir: carpeta de desarrollo (uno de los dos).
J(jlong, nativeCreate)(JNIEnv* e, jobject o, jbyteArray pack, jstring dir, jstring page) {
    AppConfig cfg; std::string err; bool ok; if (pack) { auto m = std::make_shared<std::string>(e->GetArrayLength(pack), 0); e->GetByteArrayRegion(pack, 0, (jsize)m->size(), (jbyte*)m->data()); ok = openAppMemory({(const uint8_t*)m->data(), m->size(), m}, cfg, err); } else ok = openApp(js(e, dir), "", cfg, err);
    if (!ok) { e->ThrowNew(e->FindClass("java/lang/IllegalStateException"), err.c_str()); return 0; } auto* b = new DroidBackend(); b->host = e->NewGlobalRef(o); b->engine = std::make_unique<Engine>(*b, cfg.res, cfg.manifest); std::string p = js(e, page); b->engine->load(p.empty() ? cfg.page : p); b->engine->flush(); return (jlong)b;
}
J(void, nativeDestroy)(JNIEnv* e, jobject, jlong h) { auto* b = &B(h); jobject o = b->host; b->engine.reset(); delete b; e->DeleteGlobalRef(o); }
J(void, nativeFrame)(JNIEnv*, jobject, jlong h) { B(h).engine->onFrame(0); } J(void, nativeTimer)(JNIEnv*, jobject, jlong h, jint i) { B(h).engine->onTimer((uint32_t)i); } J(void, nativeWake)(JNIEnv*, jobject, jlong h) { B(h).engine->onWake(); } J(void, nativeResize)(JNIEnv*, jobject, jlong h) { B(h).engine->onResize(); B(h).engine->flush(); }
J(jboolean, nativePointer)(JNIEnv* e, jobject, jlong h, jstring t, jint v, jfloat x, jfloat y, jfloat wx, jfloat wy, jint button, jint id, jint kind, jint buttons, jint mods, jfloat pressure, jint clicks) { PointerInfo p; p.id = id; p.kind = kind; p.buttons = buttons; p.mods = mods; p.pressure = pressure; p.clicks = clicks; bool r = B(h).engine->onPointer(js(e, t).c_str(), (ViewId)v, x, y, wx, wy, button, p); B(h).engine->flush(); return r; }
J(void, nativeColor)(JNIEnv* e, jobject, jlong h, jstring c, jboolean done) { if (auto f = B(h).colorCb) f(js(e, c), done); }
J(jboolean, nativeWheel)(JNIEnv*, jobject, jlong h, jint v, jfloat x, jfloat y, jfloat wx, jfloat wy, jfloat dx, jfloat dy, jint mods) { return B(h).engine->onWheel((ViewId)v, x, y, wx, wy, dx, dy, mods); } J(jint, nativeTouchMode)(JNIEnv*, jobject, jlong h, jint v) { return B(h).engine->touchMode((ViewId)v); } J(void, nativeVisibility)(JNIEnv*, jobject, jlong h, jboolean on) { B(h).engine->onVisibility(on); }
// Superficie de un TextureView: aquí se muestra WebGL.
J(void, nativeSurface)(JNIEnv* e, jobject, jlong h, jint v, jobject s) {
#ifdef __ANDROID__
    auto& w = B(h).windows; auto it = w.find((ViewId)v); if (it != w.end()) { ANativeWindow_release((ANativeWindow*)it->second); w.erase(it); } if (s) if (auto* n = ANativeWindow_fromSurface(e, s)) w[(ViewId)v] = n;
#endif
}
J(void, nativeAction)(JNIEnv* e, jobject, jlong h, jint v, jint a, jstring s, jdouble n) { B(h).engine->onAction((ViewId)v, (Action)a, js(e, s), n); } J(jboolean, nativeKey)(JNIEnv* e, jobject, jlong h, jstring t, jstring k, jint m) { return B(h).engine->onKey(js(e, t).c_str(), js(e, k), m); }
J(void, nativeEdit)(JNIEnv* e, jobject, jlong h, jint v, jint a, jint n, jstring s) { B(h).engine->onEdit((ViewId)v, a, n, js(e, s)); } J(void, nativeSelect)(JNIEnv*, jobject, jlong h, jint v, jint a, jint b) { B(h).engine->onSelect((ViewId)v, a, b); }
J(void, nativeDialog)(JNIEnv* e, jobject, jlong h, jint t, jobjectArray p) { std::vector<std::string> v; for (int i = 0; i < e->GetArrayLength(p); i++) v.push_back(js(e, (jstring)e->GetObjectArrayElement(p, i))); B(h).engine->onDialog((uint32_t)t, v); } J(void, nativeMenu)(JNIEnv* e, jobject, jlong h, jstring i) { B(h).engine->onMenu(js(e, i)); } J(jboolean, nativeBack)(JNIEnv*, jobject, jlong h) { return B(h).engine->back(); }
J(jstring, nativeEval)(JNIEnv* e, jobject, jlong h, jstring s) { std::string o; bool ok = B(h).engine->eval(js(e, s), o); B(h).engine->flush(); return ok ? nullptr : e->NewStringUTF(o.c_str()); }
extern "C" JNIEXPORT void JNICALL Java_com_web2native_Effects_apply(JNIEnv* e, jclass, jintArray px, jint w, jint h, jfloatArray st, jfloat k) {
    std::vector<float> f(e->GetArrayLength(st)); e->GetFloatArrayRegion(st, 0, (jsize)f.size(), f.data()); std::vector<FilterStage> l; for (size_t i = 0; i < f.size();) { FilterStage s; int t = (int)f[i++]; if (t == 0) { s.color = true; std::copy(&f[i], &f[i] + 20, s.m); i += 20; } else if (t == 1) s.blur = f[i++]; else { s.blur = -1; s.drop.x = f[i]; s.drop.y = f[i + 1]; s.drop.blur = f[i + 2]; s.drop.color = Color::rgba((uint8_t)f[i + 4], (uint8_t)f[i + 5], (uint8_t)f[i + 6], (uint8_t)f[i + 3]); i += 7; } l.push_back(s); }
    jint* p = e->GetIntArrayElements(px, nullptr); size_t n = (size_t)w * h; auto* b = (uint8_t*)p; for (size_t i = 0; i < n; i++) { uint8_t* q = b + i * 4; for (int c = 0; c < 3; c++) q[c] = (uint8_t)(q[c] * q[3] / 255); } applyStages(b, w, h, l, k, true); for (size_t i = 0; i < n; i++) { uint8_t* q = b + i * 4; if (q[3] && q[3] < 255) for (int c = 0; c < 3; c++) q[c] = (uint8_t)std::min(255, (q[c] * 255 + q[3] / 2) / q[3]); } e->ReleaseIntArrayElements(px, p, 0);
}
extern "C" JNIEXPORT void JNICALL Java_com_web2native_Sys_nativeSys(JNIEnv* e, jclass, jint id, jstring ev, jstring json, jbyteArray d) {
    SysReply f; std::string v = js(e, ev); { std::lock_guard<std::mutex> l(gSysM); auto it = gSys.find(id); if (it == gSys.end()) return; f = it->second; if (v == "ok" || v == "error" || v == "end") gSys.erase(it); } std::string b; if (d) { b.resize(e->GetArrayLength(d)); e->GetByteArrayRegion(d, 0, (jsize)b.size(), (jbyte*)b.data()); } f(v, js(e, json), std::move(b));
}
J(jint, nativeViewId)(JNIEnv* e, jobject, jlong h, jstring s) { std::string id = js(e, s); Engine& g = *B(h).engine; g.flush(); int r = 0; Document::each(g.doc.root, [&](Node* n) { if (!r && !n->isText && n->attrOr("id") == id) r = (int)g.viewId(n); }); return r; }
