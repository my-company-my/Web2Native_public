// Web2Native — árbol de cajas y motor de layout (block, inline, flex, grid, table, posicionamiento).
#pragma once
#include "backend.h"
#include "dom.h"
#include <unordered_map>

namespace w2n {
enum class BoxKind : uint8_t { Block, Text, Flex, Grid, Table, TableRow, TableCell, TableGroup, Replaced, Control, NativeTable };
struct Box {
    BoxKind kind = BoxKind::Block;
    Node* node = nullptr;              // nullptr en cajas anónimas
    uint8_t part = 0;                  // 0 elemento, 1 ::before, 2 ::after, 3+ texto anónimo n
    std::shared_ptr<const Style> style;
    Box* parent = nullptr;
    std::vector<std::unique_ptr<Box>> kids;
    std::vector<Box*> abs;             // descendientes absolute/fixed cuyo bloque contenedor es esta caja
    // geometría: border box relativa a la border box del padre
    float x = 0, y = 0, w = 0, h = 0; float stx = 0, sty = 0;  // stx, sty: desplazamiento de position: sticky, ya sumado en x, y
    float m[4] = {}, b[4] = {}, p[4] = {};
    float baseline = NaN, lastBaseline = NaN;  // primera y última línea base, relativas al borde superior
    Box* cb = nullptr;                 // bloque contenedor de absolute/fixed
    float scrollW = 0, scrollH = 0;
    // colapso de márgenes
    struct Strut { float pos = 0, neg = 0; void add(float v) { if (v > 0) pos = std::max(pos, v); else neg = std::min(neg, v); } void add(const Strut& s) { pos = std::max(pos, s.pos); neg = std::min(neg, s.neg); } float sum() const { return pos + neg; } };
    Strut mTop, mBottom; bool collapseThrough = false, soft = false;  // soft: el alto lo decide el contenedor y no sirve para resolver porcentajes
    // contenido
    TextContent text; std::vector<Box*> attach;   // attach[i]: caja del adjunto i (está en kids)
    TextMetrics metrics; Length indent = Length::fixed(0); struct Seg { uint32_t node; int off, flat, len; }; std::vector<Seg> map; int from = 0;  // tramos de texto del DOM (UTF-16); off < 0: hijo -1-off de un elemento · from: dónde empieza un trozo
    int anchor = 0;  // float dentro de una línea: bytes de texto que lo preceden
    uint8_t sub = 0; std::unique_ptr<TextContent> full;  // texto partido por un float: sub es el número de trozo y full, el texto completo en el primero
    Lazy<ControlState> control; Lazy<TableData> table; std::string image; float natW = 0, natH = 0, natRatio = 0;
    int colspan = 1, rowspan = 1;
    ViewKind viewKind = ViewKind::Container; uint32_t seq = 0;  // seq: orden en el documento
    // posición estática para absolute
    float staticX = 0, staticY = 0; Box* placeholderParent = nullptr;
    // caché de tamaños intrínsecos y de medidas de texto
    bool indefH = false; float knownH = NaN, lineMax = 0;  // flex: la altura recibida no sirve de base para porcentajes; altura que fija el contenedor antes de medir; línea más larga de una columna
    float minC = NaN, maxC = NaN; float mW = -2; ControlSize ctl; bool ctlOk = false;
    // Reutilización entre actualizaciones. key: vista; at: posición en kids del dueño; laid: colocada en esta pasada; dirty: la vista o algún descendiente cambió desde la última sincronización.
    uint64_t key = 0; uint32_t at = 0; bool laid = false, dirty = true, synced = false, pending = false; float shift = 0;  // shift: lo que vertical-align bajó el contenido de una celda
    Rect last; float lastIn[4] = {};
    struct Memo { float in[10]; bool soft, own; float w, h, base, lbase; Strut t, b; bool thr; }; struct Memos { Memo m[3]; int n = 0, at = 0, real = -1, want = -1; }; std::unique_ptr<Memos> memo;  // resultados de layoutBox con medidas ya usadas
    Box* owner() const { return placeholderParent ? placeholderParent : parent; }
    float hb() const { return b[1] + b[3] + p[1] + p[3]; }
    float vb() const { return b[0] + b[2] + p[0] + p[2]; }
    bool clips() const { return style && viewKind != ViewKind::Scroll && kind != BoxKind::Text && kind != BoxKind::Control && (style->overflowX != Overflow::Visible || style->overflowY != Overflow::Visible); }  // overflow: hidden. No se desplaza con el dedo, pero sí desde JS
    bool scrolls() const { return style && (style->overflowX == Overflow::Auto || style->overflowX == Overflow::Scroll || style->overflowY == Overflow::Auto || style->overflowY == Overflow::Scroll); }
};

struct ImageProvider { virtual ~ImageProvider() = default; virtual bool size(const std::string& src, float& w, float& h) = 0; virtual bool canvasSize(const Node*, float&, float&, float&) { return false; } virtual bool isVector(const std::string&) { return false; } virtual ViewKind mediaKind(const Node*) { return ViewKind::Video; } };

int len16(std::string_view s); size_t at16(std::string_view s, int n); bool editable(const Node* n); TextContent caretAt(const TextContent& t, int at);  // agrega un adjunto sin ancho en esa posición, para medirla
// Medidas de texto y controles ya hechas. Las cajas se crean de nuevo en cada layout, pero casi todo el texto es igual al anterior, y medir cuesta mucho: en Android cada medida cruza JNI.
// La clave solo tiene lo que cambia el tamaño: ni colores, ni nodos, ni subrayado.
class MeasureCache {
public:
    void clear() { text_.clear(); ctl_.clear(); }
    TextMetrics text(Backend& be, const TextContent& t, float maxW); ControlSize control(Backend& be, const ControlState& c);
private:
    std::unordered_map<std::string, TextMetrics> text_; std::unordered_map<std::string, ControlSize> ctl_;
};
class Layout {
public:
    Layout(Backend& b, const Env& e, ImageProvider& i, MeasureCache& m) : be(b), env(e), img(i), memo(m) {}
    std::unordered_map<const Node*, Box*>* reuse = nullptr; std::vector<uint64_t> gone;  // cajas de la actualización anterior que se pueden conservar · trozos de texto eliminados
    std::unique_ptr<Box> build(Node* root);                 // DOM con estilos -> cajas
    void run(Box& root);                                    // coloca todo en env.width × env.height
    std::vector<std::string> warnings; bool track = false; std::unique_ptr<Box> single(Node* n);  // track: anota de qué nodo sale cada tramo de texto
private:
    Backend& be; const Env& env; ImageProvider& img; MeasureCache& memo;
    int listCounter = 0;
    struct InlineCtx; std::unique_ptr<Box> take(Node* n); void settle(Box& b); bool realBox(Box& b, float w, float h, float cbW, float cbH);
    std::unique_ptr<Box> makeBox(Node* n, std::shared_ptr<const Style> s, uint8_t part);
    void buildChildren(Box& box, Node* n);
    void collect(Box& box, Node* n, InlineCtx& ic, const Style& st, uint8_t deco, Color bg);
    void pseudo(Box& box, Node* n, InlineCtx& ic, bool before, uint8_t deco);
    void flush(Box& box, InlineCtx& ic);
    void setupControl(Box& b, Node* n);
    bool nativeTableOk(Node* n, TableData& t);
    void fixTable(Box& b); void editor(Box& b, Node* root); static TextRun run(const Style& s, uint32_t node, uint8_t deco, Color bg); static bool look(const TextRun& a, const TextRun& b); static std::string hintOf(const Style& s, const Node* n);

    void edges(Box& b, float cbW);
    void minmax(const Box& b, float cbW, float cbH, bool horizontal, float& mn, float& mx) const;
    float clampW(const Box& b, float w, float cbW) const; float clampH(const Box& b, float h, float cbH) const;
    float specW(const Box& b, float cbW) const; float specH(const Box& b, float cbH) const;   // border box o NaN
    float intrinsic(Box& b, bool maxc);                      // ancho border-box mínimo o máximo por contenido
    float contentIntrinsic(Box& b, bool maxc);
    float outerIntrinsic(Box& b, bool maxc);
    float autoMin(Box& b, bool col, float content);
    float fitWidth(Box& b, float avail, float cbW);
    void layoutBox(Box& b, float w, float h, float cbW, float cbH);  // w: border box; h: border box o NaN
    struct FloatBox { float x0, y0, x1, y1; bool left; }; struct Floats { std::vector<FloatBox> f; float top = 0; }; Floats* fc = nullptr; float fox = 0, foy = 0;  // floats del contexto de bloque actual y posición de la caja actual en él
    void band(float y0, float y1, float X0, float cw, float& l, float& r, float& next) const; float clearY(Clear c) const; void placeFloat(Box& k, float X0, float Y, float cw); void splitText(Box& b, size_t& i, float cw, float x0, float y0, float y, float& h);
    void flow(Box& b, float cw, float ch, float& outH);
    void flex(Box& b, float cw, float ch, float& outH);
    void grid(Box& b, float cw, float ch, float& outH);
    void table(Box& b, float cw, float ch, float& outH);
    void text(Box& b, float cw, float& outH);
    void replacedSize(Box& b, float& w, float& h, float cbW, float cbH);
    ControlSize controlSize(Box& b);
    void place(Box& b, Box& root);                         // relative, absolute y fixed
    void layoutAbs(Box& b, Box& cb);
    void extents(Box& b);
    struct Track { float base = 0, limit = 0; TrackSize size; bool collapsed = false; };
    struct GItem { Box* b; int c, cs, r, rs; float mn = 0, mx = 0, au = 0; };  // mínimo, máximo y mínimo automático
    void placeGrid(Box& b, std::vector<GItem>& items, std::vector<TrackSize>& cols, std::vector<TrackSize>& rows, float cw, float ch);
    void sizeTracks(std::vector<Track>& t, std::vector<GItem>& items, bool col, float avail, float gap, int mode, bool stretch);
    void layoutTextAttachments(Box& b, float cw);
};
// Matriz 2D de una lista transform para una caja de w × h, respecto al centro de la caja.
void transformMatrix(const Style& s, float w, float h, float m[6]);
}  // namespace w2n
