// Web2Native — motor: une DOM, CSS, layout, JS y el backend nativo.
#pragma once
#include <array>
#include <map>
#include <mutex>
#include <set>
#include "js.h"
#include "json.h"
#include "layout.h"
#include "canvas.h"
#include "webgl.h"

namespace w2n {
struct WebHost; struct Frame; class WorkerThread; class AudioHost; struct PcmHub;
struct Manifest {
    std::string name = "Web2Native", id = "com.web2native.app", version = "1.0.0", main = "index.html", js = "quickjs", title; bool jsAotOnly = false;  // solo en w2n package
    float width = 900, height = 640; std::vector<std::string> permissions; std::map<std::string, std::string> permissionText;
    bool parse(std::string_view json, std::string& err);
    // name: "fs.read", "dialog"… scope: ruta o programa. Devuelve true si el manifiesto lo permite.
    bool allows(const std::string& name) const; std::vector<std::string> scopes(const std::string& name) const;
};
// Origen de archivos de la app: una carpeta (desarrollo) o un .w2n (empaquetado).
struct Resources {
    virtual ~Resources() = default;
    virtual bool read(const std::string& path, Blob& out) = 0;
    virtual void onChange(std::function<void()>) {}  // desarrollo: avisa desde otro hilo cuando cambia un archivo
    virtual const struct Pack* pack() const { return nullptr; }
    std::string text(const std::string& path, bool* ok = nullptr) { Blob b; bool r = read(path, b); if (ok) *ok = r; return r ? std::string((const char*)b.data, b.size) : ""; }
};
std::shared_ptr<Resources> openDir(const std::string& dir);                            // no permite salir de la carpeta
std::shared_ptr<Resources> openPack(const std::string& file, std::string& err);         // mmap
std::shared_ptr<Resources> openPackMemory(Blob b, std::string& err);
std::string resolvePath(const std::string& base, const std::string& rel);                // une rutas y normaliza ".."

enum class Action : uint8_t { Click, Input, Change, Toggle, Select, Slide, Submit, Focus, Blur, TableRow, Scroll };

class Engine : public ImageProvider {
public:
    Engine(Backend& b, std::shared_ptr<Resources> r, const Manifest& m);
    ~Engine();
    bool load(const std::string& page);      // página relativa a la raíz de la app
    void flush();                             // aplica cambios pendientes: estilo, layout y vistas
    // --- eventos del backend (siempre en el hilo principal)
    void onResize(); void onFrame(double ms); void onTimer(uint32_t id); void onWake();
    bool onPointer(const char* type, ViewId v, float x, float y, float wx, float wy, int button, PointerInfo pi = {});  // down, up, move, leave, cancel, dblclick, contextmenu. true: la página canceló el gesto
    bool onWheel(ViewId v, float x, float y, float wx, float wy, float dx, float dy, int mods);
    int touchMode(ViewId v);                       // CSS touch-action del nodo y sus padres hasta el primer contenedor con scroll: 0 libre, 1 la página maneja todo, 2 solo vertical, 3 solo horizontal
    float rem() const { auto* b = doc.root ? doc.root->base.get() : nullptr; return b && b->authorLook & 8 ? b->fontSize : 16; }  // el texto sin CSS usa el tamaño del sistema, pero rem es 16 px si el autor no fija html { font-size }
    void onVisibility(bool visible);
    void onAction(ViewId v, Action a, const std::string& s, double n);
    void onEdit(ViewId v, int start, int removed, const std::string& text); void onSelect(ViewId v, int a, int b);  // vista Editor: la persona cambió el texto · Text, campos y Editor: cambió la selección. Posiciones en UTF-16
    bool back();                                   // botón Atrás: vuelve en el historial de páginas. false si no hay a dónde volver
    void onPress(ViewId v, bool down);          // estado :active de un botón sin aspecto nativo
    bool onKey(const char* type, const std::string& key, int mods);                                 // mods: 1 shift, 2 ctrl, 4 alt, 8 meta
    void onDialog(uint32_t token, const std::vector<std::string>& paths); void onMenu(const std::string& id);
    bool size(const std::string& src, float& w, float& h) override; bool canvasSize(const Node* n, float& w, float& h, float& ratio) override; bool isVector(const std::string& src) override; ViewKind mediaKind(const Node* n) override;
    // --- acceso para pruebas, CLI y exportadores
    Document doc; const Box* root() const { return boxes_.get(); } const Env& env() const { return env_; } Box* boxOf(const Node* n) const;
    const std::vector<std::string>& warnings() const { return warnings_; } const Manifest& manifest() const { return man_; }
    bool eval(const std::string& js, std::string& out); ViewId viewId(const Node* n) { auto* v = viewOf(n); return v ? v->id : 0; } Node* nodeOf(ViewId v) const { auto i = viewKey_.find(v); return i == viewKey_.end() ? nullptr : doc.byId(views_.at(i->second).node); }
    void absRect(const Box* b, Rect& r) const;
    std::vector<const StyleSheet*> sheets() const; const std::string& page() const { return page_; } bool usedPrecomputed = false; bool runScripts = true;
    void invalidate(bool styles = true);  // todo puede haber cambiado
    enum Change { State, Attr, Children, Text }; void stale(Node* n, Change c, Node* child = nullptr);  // cambio en un solo elemento: conserva los estilos, las cajas y las vistas que no dependen de él
    double now() const; bool virtualClock = false;  // reloj virtual: lo usan las pruebas
private:
    friend struct Pack;
    Backend& be_; std::shared_ptr<Resources> res_; Manifest man_; Env env_; std::string page_; double now_ = 0;
    std::unique_ptr<JsEngine> js_; std::unique_ptr<Box> boxes_; Layout* lay_ = nullptr; std::unique_ptr<Layout> layOwn_; MeasureCache measures_;
    StyleSheet ua_; struct Sheet { const Node* node; std::string key; std::unique_ptr<StyleSheet> s; }; std::vector<Sheet> author_; RuleIndex index_; uint32_t indexGen_ = 0; bool usedInherit_ = false; bool indexDirty_ = true; bool sheetsDirty_ = true;
    using Shares = std::vector<std::pair<const Node*, std::shared_ptr<Style>>>; std::array<Shares, 24> shares_; size_t depth_ = 0; uint32_t twins_ = 0; std::shared_ptr<Style> shareStyle(Node* n);
    bool mixed_ = false;  // algún color-mix usó un color del sistema: el resultado depende del tema
    bool full_ = true, parts_ = false; void computeParts(Node* n, const Style* parent); void mark(Node* n, bool Node::*self, bool Node::*desc); void setStyle(Node* n, std::shared_ptr<Style> base, std::shared_ptr<Style> used); std::vector<uint64_t> lost_; void dropOld(std::unique_ptr<Box> old);
    std::vector<std::string> warnings_; std::set<std::string> warnSet_; bool dirty_ = true, styleDirty_ = true, fresh_ = false, inFlush_ = false, framePending_ = false;
    std::unordered_map<std::string, Blob> images_; std::vector<std::string> history_; int histPos_ = -1;
    // transiciones y animaciones
    struct Trans { int prop; Style from, to; double start; float dur, delay; Easing ease; };
    struct Anim { std::string name; double start; bool done = false; };
    struct Motion { std::vector<Trans> trans; std::vector<Anim> anims; }; std::unordered_map<uint32_t, Motion> motion_;
    // vistas
    struct View { ViewId id = 0; ViewKind kind; Rect frame{-1, -1, -1, -1}; float inset[4] = {-1, -1, -1, -1}; ViewStyle style; bool styled = false; TextContent text; Lazy<ControlState> control; bool controlSet = false; Lazy<TableData> table; std::string image; std::vector<ViewId> kids; float cw = -1, ch = -1; uint32_t node = 0; uint32_t gen = 0; float sx = 0, sy = 0, ox = 0, oy = 0; bool fromJs = false; };  // fromJs: el núcleo ya aplicó y avisó este desplazamiento. sx, sy: su desplazamiento. ox, oy: cuánto la mueve el de su contenedor overflow: hidden
    std::unordered_map<uint64_t, View> views_; std::unordered_map<ViewId, uint64_t> viewKey_; ViewId nextView_ = 1; uint32_t gen_ = 0; std::vector<ViewId> rootKids_; std::unordered_map<const Node*, Box*> nodeBox_;
    // interacción
    Node *hover_ = nullptr, *active_ = nullptr, *focus_ = nullptr; std::map<int, uint32_t> down_; std::string title_; bool titleSet_ = false; bool keyNav_ = false;
    // tareas asíncronas
    struct Mail { std::mutex m; std::vector<std::function<void()>> q; Backend* be = nullptr; void post(std::function<void()> f) { std::lock_guard<std::mutex> l(m); if (!be) return; q.push_back(std::move(f)); be->wake(); } }; std::shared_ptr<Mail> mail_ = std::make_shared<Mail>();  // sobrevive al motor: un hilo puede terminar después
    uint32_t nextToken_ = 1; std::set<std::string> picked_;

    void warn(const std::string& w); void rebuildSheets(); void invalidateStyleAttr(Node* n); uint64_t matchGen_ = 1; void computeAll(); void computeNode(Node* n, const Style* parent);
    bool containers_ = false; bool measureContainers(const Box& b); bool inContainer(const Node* n, const StyleSheet& sh, int i); Style cascade(Node* n, const Style* parent, PseudoEl pe, bool& any, bool* same = nullptr);  // same: queda en true si el resultado sería n->base, y entonces no se calcula
    void applyDecl(Style& s, const Style* parent, int prop, const Tokens& v, ParseCtx& c); bool substitute(const Tokens& in, const CustomProps* cp, Tokens& out, int depth);
    std::shared_ptr<Style> motionStyle(Node* n, std::shared_ptr<Style> base); void startTransitions(Node* n, const Style& oldBase, const Style& newBase); void flatten(Style& s); bool onlyPaint() const;
    void sync(); ViewId syncBox(Box& b, uint32_t gen, float ox = 0, float oy = 0); const Style* rootBg(const Box& root) const; void scrollBox(Node* n, float x, float y, bool smooth); std::set<uint32_t> scrolled_; std::vector<Box*> sticky_; void stick(Box& root); void restick(bool apply); ViewId backdrop(const Box& b, uint32_t gen); ViewStyle viewStyle(const Box& b); void updateStyleOnly(); View& viewFor(const Box& b); Node* nodeAt(ViewId v, float x, float y); View* viewOf(const Node* n);
    void runPageScripts(bool force = false); bool dispatch(Node* n, const char* type, const std::string& json = "{}"); void jsError(const std::string& e, const std::string& where); void initForms(Node* n); void activate(Node* n); View* focusView(Node* n); ViewId editing_ = 0; void setFocus(Node* n, bool fromNative, bool nativeToo = true); void pointerFocus(Node* n); void commitText(Node* n); std::map<uint32_t, std::string> committed_; void setChain(Node*& cur, Node* n, bool Node::*flag);
    void navigate(const std::string& href, bool push = true); void toggleRadio(Node* n); void forget(Node* sub);
    JsVal host(const std::string& op, std::vector<JsVal>& a); bool hostMedia(const std::string& op, std::vector<JsVal>& a, JsVal& out);
    // --- edición y selección de texto
    Box* textBox(uint32_t id, int part); bool editOp(const std::string& op, std::vector<JsVal>& a, JsVal& out);
    // --- iframe
    struct FrameMap { std::map<uint32_t, std::unique_ptr<Frame>> m; FrameMap(); ~FrameMap(); } frames_; Engine* parent_ = nullptr; uint32_t base_ = 0, frameNode_ = 0, hoverFrame_ = 0; std::string url_; std::function<void(const std::string&, std::function<void(bool, std::string)>)> frameGet_;
    void clearFrames(); Engine* frameOf(uint32_t id) const; Engine* frameAt(const Node* n) const; void eachFrame(const std::function<void(Engine&)>& f); void syncFrames(); void startFrame(Node* n, Frame& f); void openFrame(Node* n, Frame& f, const std::string& page, const Manifest& m, const std::string& url); bool frameOp(const std::string& op, std::vector<JsVal>& a, JsVal& out); void frameOrigin(const Engine& child, float& x, float& y) const;
    // --- canvas, SVG, WebGL, audio y workers
    std::unique_ptr<WebHost> web_; CanvasHost canvas_; std::unordered_map<uint32_t, uint32_t> canvasOf_; struct GlSlot { std::unique_ptr<WebGl> gl; uint32_t node = 0; std::shared_ptr<Surface2D> copy; }; std::map<uint32_t, GlSlot> gls_; uint32_t nextGl_ = 1; std::map<uint32_t, std::unique_ptr<WorkerThread>> workers_; uint32_t nextWorker_ = 1; std::shared_ptr<AudioHost> audio_;
    // --- pistas en vivo, reproductores y grabación
    struct Track { bool video = false; int rate = 0, ch = 0, w = 0, h = 0; uint32_t canvas = 0; bool own = false; }; std::map<uint32_t, Track> tracks_; std::shared_ptr<PcmHub> pcm_;
    struct Rec { uint32_t audio = 0, video = 0; double fps = 30, t0 = -1, paused = 0, pausedAt = -1, last = -1e9; }; std::map<uint32_t, Rec> recs_; void recordFrames(); void onLive(uint32_t id, const std::string& ev, const std::string& json, std::string d); void bindRec(uint32_t id, Rec r);
    struct MediaBox { float w = 0, h = 0; uint32_t session = 0; ViewId view = 0; bool controls = false; }; std::map<uint32_t, MediaBox> media_; std::vector<uint32_t> newMedia_; void wakeMedia(); void dropView(ViewId id);
    struct Drawn { uint64_t hash = 0; float w = 0, h = 0; std::shared_ptr<Surface2D> s; }; std::unordered_map<ViewId, Drawn> svgs_; std::map<std::string, std::unique_ptr<Document>> svgDocs_; std::map<std::string, std::shared_ptr<Surface2D>> decoded_; bool watch_ = false;
    std::shared_ptr<Surface2D> imageSurface(const std::string& src, int w = 0, int h = 0); const Node* svgDoc(const std::string& src); void presentCanvases(); void drawVector(ViewId id, const Node* svg, float w, float h, uint64_t extra); void resetMedia(); Node* hitTest(float x, float y);
};
bool selectOption(Node* sel, int idx);
}  // namespace w2n
