// Web2Native — DOM, hojas de estilo y selectores.
#pragma once
#include "style.h"
#include <functional>

namespace w2n {

struct Decl; struct MatchedRule { int layer; uint32_t spec, order; const std::vector<Decl>* d; };
/** Reglas que coinciden con un nodo, por pseudoelemento. Valen mientras no cambien el DOM, los estados ni las hojas de estilo (gen). */
struct MatchCache { uint64_t gen = 0; uint8_t done = 0; bool settled = false; float rem = 0; std::vector<MatchedRule> rules[4]; };  // settled: base ya se calculó con estas reglas y con los atributos actuales
struct Node {
    uint32_t id = 0;
    bool isText = false, jsRef = false;
    std::string tag, data;  // data: contenido si es texto
    std::vector<std::pair<std::string, std::string>> attrs;
    Node* parent = nullptr;
    std::vector<Node*> children;
    // Estado de formulario y de interacción.
    std::string value; bool dirtyValue = false;
    bool checked = false, dirtyChecked = false;
    int selected = -1;
    bool hover = false, active = false, focus = false, focusVisible = false;
    // Estilo: base (cascada) y usado (con transiciones y animaciones).
    std::shared_ptr<Style> base, style, before, after;
    std::string baseKey; std::shared_ptr<Style> baseFrom; bool baseInherit = false;  // con qué se calculó base: reglas, atributos y estilo del padre. Si no cambian, base se reutiliza
    std::unique_ptr<MatchCache> match;
    Color placeholder = Color::system(SysColor::Placeholder);

    const std::string* attr(std::string_view n) const { for (auto& a : attrs) if (a.first == n) return &a.second; return nullptr; }
    std::string attrOr(std::string_view n, std::string d = "") const { auto* a = attr(n); return a ? *a : d; }
    bool has(std::string_view n) const { return attr(n) != nullptr; }
    bool hasClass(std::string_view c) const;
    int index() const;
    std::string textContent() const;
    bool contains(const Node* n) const { for (; n; n = n->parent) if (n == this) return true; return false; }
    std::string inputType() const { return tag == "input" ? lower(attrOr("type", "text")) : ""; }
    bool disabled() const;
    void setAttr(std::string_view n, std::string_view v);
    void removeAttr(std::string_view n);
};

class Document {
public:
    Document();
    Node* root = nullptr;  // <html>
    Node* element(std::string_view tag);
    Node* text(std::string_view s);
    Node* byId(uint32_t id) const { auto it = nodes_.find(id); return it == nodes_.end() ? nullptr : it->second.get(); }
    Node* find(std::string_view tag) const;  // primer elemento con esa etiqueta
    void insert(Node* parent, Node* child, Node* before);  // before = nullptr: al final
    void detach(Node* n);
    void destroy(Node* n);  // libera el subárbol
    void parse(std::string_view html);
    void parseFragment(std::string_view html, Node* into);
    static std::string serialize(const Node* n, bool inner);
    size_t size() const { return nodes_.size(); }
    template <class F> static void each(Node* n, F&& f) { f(n); for (size_t i = 0; i < n->children.size(); i++) each(n->children[i], f); }
private:
    std::unordered_map<uint32_t, std::unique_ptr<Node>> nodes_;
    uint32_t next_ = 1;
    Node* make();
};

// ---------------------------------------------------------------- selectores
struct Selector;
struct Simple {
    enum K : uint8_t { Tag, Class, Id, Attr, Hover, Active, Focus, FocusVisible, FocusWithin, Checked, Disabled, Enabled, Root, Empty, Nth, NthLast, NthType, NthLastType,
                       Not, Is, Where, Has, Link, PlaceholderShown, Required, Optional, ReadOnly, Indeterminate, Never } k;
    std::string name, value;
    char op = 0;   // Attr: 0 existe, '=', '~', '|', '^', '$', '*'
    bool ci = false;
    int a = 0, b = 0;
    std::vector<Selector> subs;
};
struct Compound { char comb = 0; std::vector<Simple> parts; };  // comb: relación con el compuesto anterior (' ', '>', '+', '~')
enum class PseudoEl : uint8_t { None, Before, After, Placeholder, Unsupported };
struct Selector {
    std::vector<Compound> chain;  // de izquierda a derecha
    PseudoEl pseudo = PseudoEl::None;
    uint32_t spec = 0;
};
bool parseSelectorList(const Token* b, const Token* e, std::vector<Selector>& out, bool relative = false);
bool parseSelectorList(std::string_view s, std::vector<Selector>& out);
bool matches(const Selector& s, const Node* n, const Node* scope = nullptr);

struct Rule {
    std::vector<Selector> selectors;
    std::vector<Decl> decls;
    int media = -1, layer = -1;  // layer: índice en StyleSheet::layers, -1 sin capa
    bool ua = false;
};
struct Keyframe { float at; std::vector<Decl> decls; };
struct FontFace { std::string family, src; int weight = 400; bool italic = false; };

struct StyleSheet {
    std::vector<Rule> rules;
    std::vector<Tokens> media;  // condiciones; las anidadas se unen con "and"
    std::map<std::string, std::vector<Keyframe>> keyframes;
    std::vector<FontFace> fonts;
    std::vector<std::string> warnings, layers;
    using Import = std::function<std::string(const std::string&)>;
    void parse(std::string_view css, bool ua, const Import& imp = {}, int media = -1, int depth = 0);
    bool mediaMatches(int idx, const Env& env) const;
};
std::vector<Decl> parseDecls(std::string_view css, std::vector<std::string>* warnings = nullptr);
bool isSvgTag(const std::string& tag);
bool evalMedia(const Tokens& q, const Env& env);

// Índice por id, clase y etiqueta para no probar todas las reglas con cada nodo.
struct RuleIndex {
    struct Ref { const Rule* rule; const Selector* sel; uint32_t order; int layer; };
    std::unordered_map<std::string, std::vector<Ref>> id, cls, tag;
    std::vector<Ref> any;
    bool usesHover = false, usesActive = false, usesFocus = false; int styleAttr = 0;  // selectores como [style*=…]: 0 no hay, 1 miran al propio nodo, 2 también a sus antecesores, 3 a cualquier otro
    void build(const std::vector<const StyleSheet*>& sheets, const Env& env);
};
std::string uaStylesheet(const Env& env);
}  // namespace w2n
