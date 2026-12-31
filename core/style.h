// Web2Native — tipos de valores CSS y estilo calculado.
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace w2n {

constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
inline bool def(float v) { return !std::isnan(v); }  // true si el tamaño es definido

// ---------------------------------------------------------------- tokens
enum class Tok : uint8_t { None, Ident, Func, At, Hash, String, Url, WS, Dim, Delim, Num, Pct, Colon, Semi, Comma,
                           LBracket, RBracket, LParen, RParen, LBrace, RBrace, Bad };
struct Token {
    Tok type = Tok::None;
    uint8_t flags = 0;  // bit0 decimal, bit1 con signo
    float num = 0;
    std::string s;
    bool is(Tok t) const { return type == t; }
    bool delim(char c) const { return type == Tok::Delim && s.size() == 1 && s[0] == c; }
    bool ident(std::string_view v) const;
    bool func(std::string_view v) const;
    bool operator==(const Token& o) const { return type == o.type && num == o.num && s == o.s; }
};
using Tokens = std::vector<Token>;
Tokens tokenizeCss(std::string_view css);
std::string tokensToString(const Tokens& t);
std::string lower(std::string_view s);

// ---------------------------------------------------------------- color
// Los colores del sistema no se resuelven en el núcleo: el backend usa su color dinámico (modo claro/oscuro).
enum class SysColor : uint8_t { None, CanvasText, SecondaryText, Canvas, Link, Accent, Separator, Placeholder,
                                Field, FieldText, ButtonFace, ButtonText, Selection, Fill, Error };
struct Color {
    enum Kind : uint8_t { RGB, Current, System } kind = RGB;
    SysColor sys = SysColor::None;
    uint8_t r = 0, g = 0, b = 0, a = 0;
    static Color rgba(int r, int g, int b, int a = 255) { Color c; c.r = r; c.g = g; c.b = b; c.a = a; return c; }
    static Color system(SysColor s) { Color c; c.kind = System; c.sys = s; c.a = 255; return c; }
    static Color current() { Color c; c.kind = Current; c.a = 255; return c; }
    bool transparent() const { return kind == RGB && a == 0; }
    bool operator==(const Color&) const = default;
};

// ---------------------------------------------------------------- longitudes
struct CalcExpr;  // min()/max()/clamp() con porcentajes
struct Length {
    enum Kind : uint8_t { Auto, Fixed, MinContent, MaxContent, FitContent, None, Expr } kind = Auto;
    float px = 0, pct = 0;  // valor = px + pct * base (pct ya dividido entre 100)
    std::shared_ptr<const CalcExpr> expr;
    static Length fixed(float v) { Length l; l.kind = Fixed; l.px = v; return l; }
    static Length percent(float p) { Length l; l.kind = Fixed; l.pct = p; return l; }
    static Length of(Kind k) { Length l; l.kind = k; return l; }
    bool isAuto() const { return kind == Auto; }
    bool hasPct() const;
    // Devuelve NaN si no se puede resolver (auto, palabras clave o porcentaje de base indefinida).
    float resolve(float base) const;
    float resolveOr(float base, float fallback) const { float v = resolve(base); return def(v) ? v : fallback; }
    bool operator==(const Length&) const;
};
struct CalcExpr {
    enum Op : uint8_t { Leaf, Min, Max, Add, Mul } op = Leaf;
    float px = 0, pct = 0, k = 1;
    std::vector<CalcExpr> args;
    float eval(float base) const;
    bool hasPct() const;
    bool operator==(const CalcExpr&) const = default;
};

// ---------------------------------------------------------------- enumeraciones
enum class Display : uint8_t { None, Contents, Inline, Block, InlineBlock, Flex, InlineFlex, Grid, InlineGrid, Table, InlineTable,
                               TableRow, TableCell, TableRowGroup, TableHeaderGroup, TableFooterGroup, TableCaption, TableColumn, ListItem };
enum class Position : uint8_t { Static, Relative, Absolute, Fixed, Sticky };
enum class BorderStyle : uint8_t { None, Solid, Dashed, Dotted, Double };
enum class Overflow : uint8_t { Visible, Hidden, Scroll, Auto };
enum class Appearance : uint8_t { Auto, None };
enum class FlexDir : uint8_t { Row, RowReverse, Column, ColumnReverse };
enum class FlexWrap : uint8_t { NoWrap, Wrap, WrapReverse };
enum class Align : uint8_t { Auto, Normal, Start, End, Center, Stretch, Baseline, SpaceBetween, SpaceAround, SpaceEvenly };
enum class TextAlign : uint8_t { Start, Left, Right, Center, Justify, End };
enum class WhiteSpace : uint8_t { Normal, NoWrap, Pre, PreWrap, PreLine };
enum class TextTransform : uint8_t { None, Upper, Lower, Capitalize };
enum class VAlign : uint8_t { Baseline, Top, Middle, Bottom, Sub, Super };
enum class Cursor : uint8_t { Auto, Default, Pointer, Text, Move, NotAllowed, Crosshair, Grab, ColResize, RowResize, None };
enum class ObjectFit : uint8_t { Fill, Contain, Cover, None, ScaleDown };
enum class ListStyle : uint8_t { Disc, Circle, Square, Decimal, None };
enum class OverflowWrap : uint8_t { Normal, BreakWord, Anywhere };
enum TextDeco : uint8_t { DecoUnderline = 1, DecoLineThrough = 2, DecoOverline = 4 };

struct GradientStop { Color color; float pos = NaN; bool operator==(const GradientStop& o) const { return color == o.color && (pos == o.pos || (pos != pos && o.pos != o.pos)); } };
struct Gradient { float angle = 180; bool radial = false; std::vector<GradientStop> stops; bool operator==(const Gradient&) const = default; };
struct Shadow { float x = 0, y = 0, blur = 0, spread = 0; Color color = Color::current(); bool inset = false; bool operator==(const Shadow&) const = default; };
struct TransformOp { enum K : uint8_t { Translate, Scale, Rotate, SkewX, SkewY, Matrix } k = Translate; Length x, y; float a = 0, b = 0, m[6] = {1, 0, 0, 1, 0, 0};
    bool operator==(const TransformOp& o) const { for (int i = 0; i < 6; i++) if (m[i] != o.m[i]) return false; return k == o.k && x == o.x && y == o.y && a == o.a && b == o.b; } };
struct Easing { enum K : uint8_t { Bezier, Steps } k = Bezier; float x1 = .25f, y1 = .1f, x2 = .25f, y2 = 1; int steps = 1; bool jumpStart = false;
    float at(float t) const; bool operator==(const Easing&) const = default; };
struct Transition { std::string prop = "all"; float dur = 0, delay = 0; Easing ease; bool operator==(const Transition&) const = default; };
struct Animation { std::string name = "none"; float dur = 0, delay = 0, iter = 1; bool reverse = false, alternate = false, fillFwd = false, fillBack = false, paused = false; Easing ease;
    bool operator==(const Animation&) const = default; };
struct TrackSize { Length min, max; float fr = 0; bool fitContent = false; bool operator==(const TrackSize&) const = default; };
struct TrackList {
    std::vector<TrackSize> tracks;                 // pistas ya expandidas; repeat(auto-*) queda aparte
    int autoIndex = -1; bool autoFit = false;      // posición donde se inserta repeat(auto-fill|auto-fit)
    std::vector<TrackSize> autoTracks;
    std::vector<std::pair<std::string, int>> names;  // [nombre] -> número de línea (desde 1)
    bool operator==(const TrackList&) const = default;
};
struct GridLine { enum K : uint8_t { Auto, Line, Span, Name } k = Auto; int n = 1; std::string name; bool operator==(const GridLine&) const = default; };

using CustomProps = std::map<std::string, Tokens>;

// ---------------------------------------------------------------- estilo calculado
// Orden de lados: arriba, derecha, abajo, izquierda.
// filter y backdrop-filter. Drop usa s; las demás, v (desenfoque en px, giro en grados, el resto como proporción).
struct Filter { enum K : uint8_t { Blur, Brightness, Contrast, Gray, Hue, Invert, Opacity, Saturate, Sepia, Drop }; uint8_t k = Blur; float v = 0; Shadow s; bool operator==(const Filter&) const = default; };
struct FilterStage { bool color = false; float m[20] = {}; float blur = 0; Shadow drop; };  // matriz de color 4×5 (valores 0–1), desenfoque o sombra
std::vector<FilterStage> filterStages(const std::vector<Filter>& f);
enum class MixBlend : uint8_t { Normal, Multiply, Screen, Overlay, Darken, Lighten, ColorDodge, ColorBurn, HardLight, SoftLight, Difference, Exclusion, Hue, Saturation, Color, Luminosity, PlusLighter };
enum class Float : uint8_t { None, Left, Right }; enum class Clear : uint8_t { None, Left, Right, Both };
struct Style {
    // --- heredadas
    Color color = Color::system(SysColor::CanvasText);
    std::vector<std::string> fontFamily{"system-ui"};
    float fontSize = 16;
    int fontWeight = 400;
    bool italic = false;
    float lineHeight = 0;            // 0 = normal
    bool lineHeightNumber = false;   // true: multiplicador de font-size
    float letterSpacing = 0;
    TextAlign textAlign = TextAlign::Start;
    TextTransform textTransform = TextTransform::None;
    WhiteSpace whiteSpace = WhiteSpace::Normal;
    OverflowWrap overflowWrap = OverflowWrap::Normal;
    ListStyle listStyle = ListStyle::Disc;
    Cursor cursor = Cursor::Auto;
    Color accentColor = Color::system(SysColor::Accent);
    bool visible = true, pointerEvents = true, userSelect = true;
    bool borderCollapse = false;
    float borderSpacing[2] = {0, 0};
    std::shared_ptr<const std::map<std::string, std::string>> svg;  // fill, stroke… (heredadas): solo las usa el dibujo de SVG
    std::vector<Shadow> textShadow; Length textIndent = Length::fixed(0);
    uint8_t textDecoration = 0;      // se propaga a los descendientes inline
    // --- no heredadas
    Display display = Display::Inline;
    Position position = Position::Static;
    bool borderBox = false;
    Length width, height, minWidth, minHeight, maxWidth = Length::of(Length::None), maxHeight = Length::of(Length::None);
    Length margin[4] = {Length::fixed(0), Length::fixed(0), Length::fixed(0), Length::fixed(0)};
    Length padding[4] = {Length::fixed(0), Length::fixed(0), Length::fixed(0), Length::fixed(0)};
    Length inset[4];
    float borderWidth[4] = {3, 3, 3, 3};
    BorderStyle borderStyle[4] = {};
    Color borderColor[4] = {Color::current(), Color::current(), Color::current(), Color::current()};
    Length radius[4] = {Length::fixed(0), Length::fixed(0), Length::fixed(0), Length::fixed(0)};
    Color background;
    std::vector<Gradient> gradient;   // degradados simples: los pinta la plataforma
    std::string clipPath;            // clip-path: polygon, circle, ellipse o inset
    bool wordBreak = false; float outlineWidth = 0, outlineOffset = 0; bool outlineOn = false; Color outlineColor = Color{Color::Current};
    bool pixelated = false;          // image-rendering: pixelated
    std::string bgImage, bgSize, bgPos, bgRepeat;  // texto CSS. Con url(), tamaño propio o degradados complejos lo pinta el núcleo
    bool bgDrawn() const { return !bgImage.empty() && (gradient.empty() || (!bgSize.empty() && bgSize != "auto") || bgRepeat == "no-repeat" || std::any_of(gradient.begin(), gradient.end(), [](const Gradient& g) { return g.radial; })); }  // el degradado radial de cada sistema no tiene la forma, el centro ni el tamaño de CSS
    std::vector<Shadow> shadow;
    float opacity = 1;
    std::vector<TransformOp> transform;
    Length transformOrigin[2] = {Length::percent(.5f), Length::percent(.5f)};
    Overflow overflowX = Overflow::Visible, overflowY = Overflow::Visible;
    bool textEllipsis = false;
    std::optional<int> zIndex;
    Appearance appearance = Appearance::Auto;
    uint8_t authorLook = 0;          // el autor definió fondo (1), borde (2) relleno (4) o tamaño de letra (8): como en los navegadores, 1 y 2 quitan el aspecto nativo
    std::vector<Filter> filter, backdropFilter; MixBlend blend = MixBlend::Normal; bool isolate = false, flowRoot = false; Float floating = Float::None; Clear clear = Clear::None;
    uint8_t containerType = 0; std::vector<std::string> containerName;  // 1 inline-size, 2 size
    uint8_t touchAction = 0;         // 1: la página maneja los gestos (none), 2: solo desplazamiento vertical, 3: solo horizontal
    bool native() const { return appearance == Appearance::Auto && !(authorLook & 3); }
    ObjectFit objectFit = ObjectFit::Fill;
    float aspectRatio = 0;
    VAlign verticalAlign = VAlign::Baseline;
    FlexDir flexDirection = FlexDir::Row;
    FlexWrap flexWrap = FlexWrap::NoWrap;
    Align justifyContent = Align::Normal, alignItems = Align::Normal, alignContent = Align::Normal, alignSelf = Align::Auto,
          justifyItems = Align::Normal, justifySelf = Align::Auto;
    float flexGrow = 0, flexShrink = 1;
    Length flexBasis;
    int order = 0;
    Length rowGap = Length::fixed(0), columnGap = Length::fixed(0);
    TrackList gridColumns, gridRows;
    std::vector<TrackSize> gridAutoColumns, gridAutoRows;
    std::vector<std::vector<std::string>> gridAreas;
    bool gridFlowColumn = false, gridDense = false;
    GridLine gridColumnStart, gridColumnEnd, gridRowStart, gridRowEnd;
    std::string content; bool hasContent = false;   // ::before y ::after
    std::vector<Transition> transition;
    std::vector<Animation> animation;
    std::shared_ptr<const CustomProps> custom;      // variables --x (heredadas)
    bool viewportDependent = false;                 // usa vw/vh: no se puede precalcular en el binario

    float border(int side) const { return borderStyle[side] == BorderStyle::None ? 0 : borderWidth[side]; }
    float lineHeightPx() const { return lineHeightNumber ? lineHeight * fontSize : lineHeight; }  // 0 = normal
    void inheritFrom(const Style& p); bool sameInherited(const Style& o) const;  // sameInherited: un hijo hereda lo mismo de los dos

    static bool same(const Style& a, const Style& b) { if (&a == &b) return true; bool eq = a.custom == b.custom; visit(a, [&](auto& f) { if (eq) eq = f == *reinterpret_cast<std::remove_reference_t<decltype(f)>*>(reinterpret_cast<const char*>(&b) + (reinterpret_cast<const char*>(&f) - reinterpret_cast<const char*>(&a))); }); return eq; }
    // Recorre todos los campos que se guardan en el binario .w2n. El orden es parte del formato.
    template <class S, class F> static void visit(S& s, F&& f) {
        f(s.color); f(s.fontFamily); f(s.fontSize); f(s.fontWeight); f(s.italic); f(s.lineHeight); f(s.lineHeightNumber);
        f(s.letterSpacing); f(s.textAlign); f(s.textTransform); f(s.whiteSpace); f(s.overflowWrap); f(s.listStyle); f(s.cursor);
        f(s.accentColor); f(s.visible); f(s.pointerEvents); f(s.userSelect); f(s.borderCollapse); f(s.borderSpacing[0]); f(s.borderSpacing[1]);
        f(s.textDecoration); f(s.display); f(s.position); f(s.borderBox); f(s.width); f(s.height); f(s.minWidth); f(s.minHeight);
        f(s.maxWidth); f(s.maxHeight);
        for (int i = 0; i < 4; i++) { f(s.margin[i]); f(s.padding[i]); f(s.inset[i]); f(s.borderWidth[i]); f(s.borderStyle[i]); f(s.borderColor[i]); f(s.radius[i]); }
        f(s.background); f(s.gradient); f(s.shadow); f(s.opacity); f(s.transform); f(s.transformOrigin[0]); f(s.transformOrigin[1]);
        f(s.overflowX); f(s.overflowY); f(s.textEllipsis); f(s.zIndex); f(s.appearance); f(s.objectFit); f(s.aspectRatio); f(s.verticalAlign);
        f(s.flexDirection); f(s.flexWrap); f(s.justifyContent); f(s.alignItems); f(s.alignContent); f(s.alignSelf); f(s.justifyItems);
        f(s.justifySelf); f(s.flexGrow); f(s.flexShrink); f(s.flexBasis); f(s.order); f(s.rowGap); f(s.columnGap); f(s.gridColumns); f(s.gridRows);
        f(s.gridAutoColumns); f(s.gridAutoRows); f(s.gridAreas); f(s.gridFlowColumn); f(s.gridDense); f(s.gridColumnStart); f(s.gridColumnEnd);
        f(s.gridRowStart); f(s.gridRowEnd); f(s.content); f(s.hasContent); f(s.transition); f(s.animation); f(s.viewportDependent); f(s.svg); f(s.pixelated); f(s.clipPath); f(s.wordBreak); f(s.outlineWidth); f(s.outlineOffset); f(s.outlineOn); f(s.outlineColor); f(s.bgImage); f(s.bgSize); f(s.bgPos); f(s.bgRepeat); f(s.authorLook); f(s.touchAction); f(s.textShadow); f(s.textIndent); f(s.filter); f(s.backdropFilter); f(s.blend); f(s.isolate); f(s.flowRoot); f(s.floating); f(s.clear); f(s.containerType); f(s.containerName);
    }
};

// ---------------------------------------------------------------- entorno y propiedades
enum class Platform : uint8_t { Headless, MacOS, IOS, Android, Windows };
const char* platformName(Platform p);
struct Env {
    Platform platform = Platform::Headless;
    float width = 800, height = 600, scale = 1;
    bool dark = false, reducedMotion = false, touch = false;
    float systemFontSize = 16;   // tamaño del texto de cuerpo en la plataforma
    float pageMargin = 8;        // margen de body sin CSS
    float paragraphSpacing = 1;  // en em
};

struct PropDef {
    const char* name;
    bool inherited;
    int phase;  // 0 = fuente (los em dependen de ella), 1 = lo demás
    bool (*parse)(Style&, const Tokens&, struct ParseCtx&);
    void (*copy)(Style&, const Style&);
    bool (*equal)(const Style&, const Style&);
    void (*lerp)(Style&, const Style& a, const Style& b, float t);  // nullptr = discreta
};
struct ParseCtx {
    const Env* env;
    const Style* parent;
    float rootFontSize = 16;
    float cw = -1, ch = -1;  // contenedor más cercano, para cqw y cqh
    bool viewport = false;  // sale en true si el valor usó unidades del viewport
};
const std::vector<PropDef>& props();
int propId(std::string_view name);               // -1 si no existe
struct Decl { int prop = -1; std::string custom; Tokens value; bool important = false, hasVar = false; };
// Expande los atajos (margin, flex, grid-area…). Devuelve false si la propiedad no existe.
bool expandShorthand(const std::string& name, const Tokens& value, std::vector<std::pair<int, Tokens>>& out);
bool isShorthand(std::string_view name);
int shorthandId(std::string_view name);          // id >= 1000
int shorthandCount();
const char* propName(int id);

extern thread_local const std::function<Color(const Color&)>* gMixColor;  // durante la cascada: valor real de un color del sistema o de currentcolor, para color-mix
bool parseColor(const Token* t, size_t n, size_t& used, Color& out);
bool parseColorString(std::string_view s, Color& out);
}  // namespace w2n
