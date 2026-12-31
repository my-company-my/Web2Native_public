// Web2Native — contrato entre el núcleo y cada plataforma.
// El núcleo decide estilos y posiciones. El backend crea vistas nativas, mide texto y controles, y envía eventos.
#pragma once
#include <functional>
#include "style.h"
#include "surface.h"

namespace w2n {
struct AudioData;
struct Rect { float x = 0, y = 0, w = 0, h = 0; bool operator==(const Rect&) const = default; };
using ViewId = uint32_t;

enum class ViewKind : uint8_t { Container, Scroll, Text, Image, Button, TextField, TextArea, Checkbox, Radio, Switch, Select, Slider, Progress, Table, Canvas, Video, Editor };  // Canvas: muestra una Surface2D o un contexto de OpenGL. Video: contiene la imagen y los controles de un reproductor (orden "view" de player.open)

// ---- texto: un bloque de texto es UNA vista nativa; cada etiqueta inline es un rango (run).
struct TextRun {
    std::string text;               // UTF-8. Un adjunto usa U+FFFC
    std::vector<std::string> family; float size = 16; int weight = 400; bool italic = false;
    Color color, background; uint8_t deco = 0; float letterSpacing = 0; float rise = 0;
    int attachment = -1;            // índice en attachments
    uint32_t node = 0;              // nodo DOM dueño del rango
    Cursor cursor = Cursor::Auto; std::vector<Shadow> shadow;
    bool operator==(const TextRun&) const = default;
};
struct TextAttachment { float w = 0, h = 0, baseline = 0; bool operator==(const TextAttachment&) const = default; };
// Párrafo de un editor: separación con el anterior, sangría izquierda, sangría de la primera línea, alto de línea (0: normal) y alineación.
struct TextPara { float before = 0, left = 0, first = 0, line = 0; TextAlign align = TextAlign::Start; bool operator==(const TextPara&) const = default; };
struct TextContent {
    std::vector<TextRun> runs; std::vector<TextAttachment> attachments;
    TextAlign align = TextAlign::Start; float lineHeight = 0;  // 0 = normal
    bool wrap = true, ellipsis = false, breakAnywhere = false, selectable = false;
    float indent = 0; bool editable = false; std::string hint; Color hintColor; std::vector<TextPara> paras; float tail = 0;  // editable: vista Editor (contenteditable) · hint: texto de ayuda
    Color selBack, selText;  // text-indent en px · ::selection (transparente: colores del sistema)
    bool operator==(const TextContent&) const = default;
};
// Valor que la mayoría de las cajas no usa: ocupa memoria solo si se escribe.
template <class T> struct Lazy { std::unique_ptr<T> p; Lazy() = default; Lazy(Lazy&&) = default; Lazy& operator=(Lazy&&) = default; Lazy(const Lazy& o) : p(o.p ? std::make_unique<T>(*o.p) : nullptr) {} Lazy& operator=(const Lazy& o) { p = o.p ? std::make_unique<T>(*o.p) : nullptr; return *this; } T& operator*() { if (!p) p = std::make_unique<T>(); return *p; } T* operator->() { return &**this; } const T& operator*() const { static const T none; return p ? *p : none; } const T* operator->() const { return &**this; } };
struct TextMetrics { float w = 0, h = 0, firstBaseline = 0, lastBaseline = 0; std::vector<Rect> attachments; };

// ---- controles
struct ControlState {
    ViewKind kind = ViewKind::Button;
    std::string text, placeholder; std::string type = "text";  // type: text, password, email, number, search, date…
    bool enabled = true, checked = false, native = true, readOnly = false, primary = false;
    std::vector<std::string> options; std::vector<bool> optionDisabled; int selected = -1;
    float value = 0, min = 0, max = 100, step = 1; bool indeterminate = false;
    int rows = 2, cols = 20;
    float lineHeight = 0;  // line-height de CSS en un <textarea>; 0 = el del control nativo. El cursor debe caer en los mismos renglones que en el navegador
    std::vector<std::string> family; float fontSize = 0; int weight = 400; bool italic = false;  // fontSize 0 = la del control nativo
    Color color, placeholderColor, tint; TextAlign align = TextAlign::Start; bool dark = false;  // dark: el fondo que tiene debajo es oscuro
    bool themed() const { return kind == ViewKind::Checkbox || kind == ViewKind::Radio || kind == ViewKind::Switch || kind == ViewKind::Slider || kind == ViewKind::Progress; }  // sin texto propio: el tema claro u oscuro sale de «dark»
    bool operator==(const ControlState&) const = default;
};
struct ControlSize { float w = 0, h = 0, baseline = 0; };
struct TableData {
    std::vector<std::string> header; std::vector<std::vector<std::string>> rows; std::vector<uint32_t> rowNodes; std::vector<float> widths;
    bool operator==(const TableData&) const = default;
};

// ---- decoración de una vista
struct ViewStyle {
    Color background; std::vector<Gradient> gradient;
    float borderWidth[4] = {}; BorderStyle borderStyle[4] = {}; Color borderColor[4]; float radius[4] = {};
    std::vector<Shadow> shadow; float opacity = 1; float transform[6] = {1, 0, 0, 1, 0, 0};  // matriz respecto al centro de la vista
    bool clip = false, visible = true, hitTest = true; Cursor cursor = Cursor::Auto;
    ObjectFit fit = ObjectFit::Fill; bool pixelated = false; std::vector<float> clipPoly; bool scrollX = false, scrollY = false; std::string label;  // label: accesibilidad
    std::string role; std::vector<Filter> filter, backdrop; MixBlend blend = MixBlend::Normal; bool isolate = false;
    bool operator==(const ViewStyle&) const = default;
};
struct Blob { const uint8_t* data = nullptr; size_t size = 0; std::shared_ptr<void> owner; };  // owner mantiene viva la memoria (o el mmap)

struct MenuItem { std::string id, title, key; bool separator = false, enabled = true, checked = false; std::vector<MenuItem> items; };
struct DialogRequest { enum K { Open, Save, Folder } kind = Open; std::string title, name; std::vector<std::string> extensions; bool multiple = false; uint32_t token = 0; };

// ---- punteros y OpenGL
struct PointerInfo { int id = 1, kind = 0, buttons = 0, mods = 0, clicks = 1; float pressure = 0; };  // kind: 0 ratón, 1 toque, 2 lápiz · buttons: 1 izq, 2 der, 4 central · mods: 1 shift, 2 ctrl, 4 alt, 8 meta
// Contexto de OpenGL de la plataforma. WebGL dibuja en un framebuffer propio (framebuffer() es el que representa a la pantalla).
struct GlContext {
    virtual ~GlContext() = default; virtual bool current() = 0; virtual void* proc(const char* name) = 0; virtual bool es() const = 0;  // es: OpenGL ES. false: OpenGL de escritorio 3.3 o posterior, perfil core
    // El núcleo entrega el resultado como textura RGBA de w×h, con el origen abajo. Devuelve false si la plataforma no sabe mostrarla: entonces se copia a una Surface2D.
    virtual bool present(ViewId, unsigned texture, int w, int h, bool opaque) { return false; }
};
struct FontFaceInfo { std::string family; int weight = 400; bool italic = false; };

using SysReply = std::function<void(const std::string& event, const std::string& json, std::string data)>;  // se puede llamar desde cualquier hilo

class Backend {
public:
    virtual ~Backend() = default;
    virtual Env environment() = 0;
    // vistas
    virtual void createView(ViewId id, ViewKind kind) = 0;
    virtual void destroyView(ViewId id) = 0;
    virtual void setChildren(ViewId id, const std::vector<ViewId>& kids) = 0;  // id 0 = raíz de la ventana
    virtual void setFrame(ViewId id, Rect frame, const float inset[4]) = 0;       // inset: borde + relleno
    virtual void setStyle(ViewId id, const ViewStyle& s) = 0;
    virtual void setText(ViewId id, const TextContent& t) = 0;
    virtual void setControl(ViewId id, const ControlState& c) = 0;
    virtual void setImage(ViewId id, const std::string& key, const Blob& data) = 0;
    virtual void setTable(ViewId id, const TableData& t) = 0;
    virtual void setContentSize(ViewId id, float w, float h) = 0;                  // solo Scroll
    virtual void scrollTo(ViewId id, float x, float y, bool animated) = 0;
    virtual void focus(ViewId id, bool on) = 0;
    virtual void setSelection(ViewId id, int a, int b) {}                          // Text, TextField, TextArea y Editor. Posiciones en UTF-16
    // medidas
    virtual TextMetrics measureText(const TextContent& t, float maxWidth) = 0;     // maxWidth < 0: sin límite
    virtual ControlSize measureControl(const ControlState& c) = 0;
    virtual ControlSize measureTable(const TableData& t, float maxWidth) = 0;
    virtual bool imageSize(const std::string& key, const Blob& data, float& w, float& h) = 0;
    // dibujo. nullptr: la plataforma no lo ofrece
    virtual std::shared_ptr<Surface2D> createSurface(int w, int h) { return nullptr; }
    virtual std::shared_ptr<Surface2D> decodeImage(const Blob& data) { return nullptr; }
    virtual void setSurface(ViewId id, std::shared_ptr<Surface2D> s) {}              // vista Canvas: se llama cada vez que cambia el contenido
    virtual std::unique_ptr<GlContext> createGl() { return nullptr; }
    virtual bool decodeAudio(const uint8_t* data, size_t size, AudioData& out) { return false; }  // formatos del sistema (MP3, AAC, FLAC…). Se llama desde otro hilo
    virtual void didFlush() {}  // el núcleo terminó de enviar cambios: momento para rehacer filtros que dependen del contenido
    virtual std::shared_ptr<Surface2D> mediaFrame(uint32_t session) { return nullptr; }  // cuadro actual de un reproductor, para canvas y WebGL
    virtual int hitText(ViewId id, float x, float y) = 0;                          // índice del run, -1 si no hay
    virtual Color resolve(SysColor c) = 0;                                         // para interpolar colores del sistema
    virtual void registerFont(const FontFaceInfo& f, const Blob& data) = 0;
    // tiempo
    virtual void requestFrame() = 0;                 // -> Engine::onFrame(ms)
    virtual void setTimer(uint32_t id, double ms) = 0;  // -> Engine::onTimer(id)
    virtual void wake() = 0;                         // llamable desde cualquier hilo -> Engine::onWake()
    // servicios del sistema
    virtual void setTitle(const std::string& t) = 0;
    virtual void windowCommand(const std::string& cmd, float a, float b) = 0;      // close, minimize, maximize, fullscreen, resize
    virtual void setMenu(const std::vector<MenuItem>& m) = 0;
    virtual int alert(const std::string& kind, const std::string& msg, std::string& input) = 0;  // alert | confirm | prompt
    virtual void fileDialog(const DialogRequest& r) = 0;                           // -> Engine::onDialog(token, rutas)
    virtual void pickColor(ViewId near, const std::string& hex, std::function<void(std::string hex, bool done)> cb) {}  // cb se llama con cada cambio; done: se cerró el selector
    virtual void notify(const std::string& title, const std::string& body) = 0;
    virtual std::string clipboardGet() = 0;
    virtual void clipboardSet(const std::string& s) = 0;
    virtual void openUrl(const std::string& url) = 0;
    virtual void openWindow(const std::string& page, const std::string& title, float w, float h) = 0;
    virtual bool system(uint32_t id, const std::string& op, const std::string& json, std::string data, const SysReply& reply) { return false; }  // core/system.h. Una op que empieza con "." es una orden para una sesión abierta. false: no existe en esta plataforma
    virtual std::string dataDir() = 0;
    virtual void log(const std::string& level, const std::string& msg) = 0;
};
}  // namespace w2n
