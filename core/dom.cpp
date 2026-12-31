// Web2Native — DOM: árbol, análisis HTML5 (lexbor) y serialización.
#include <map>
#include "dom.h"
#include <algorithm>
#include <cstring>
#include "../third_party/lexbor/lexbor_bridge.h"

namespace w2n {

bool Node::hasClass(std::string_view c) const {
    auto* a = attr("class"); if (!a) return false;
    size_t i = 0, n = a->size();
    while (i < n) {
        while (i < n && strchr(" \t\n\r\f", (*a)[i])) i++;
        size_t j = i; while (j < n && !strchr(" \t\n\r\f", (*a)[j])) j++;
        if (j - i == c.size() && a->compare(i, j - i, c) == 0 && j > i) return true;
        i = j;
    }
    return false;
}
int Node::index() const { if (!parent) return -1; auto& c = parent->children; return int(std::find(c.begin(), c.end(), this) - c.begin()); }
std::string Node::textContent() const { if (isText) return data; std::string r; for (auto* c : children) r += c->textContent(); return r; }
bool Node::disabled() const {
    if (has("disabled")) return true;
    for (auto* p = parent; p; p = p->parent) if (p->tag == "fieldset" && p->has("disabled")) return true;
    return false;
}
void Node::setAttr(std::string_view n, std::string_view v) { for (auto& a : attrs) if (a.first == n) { a.second = v; return; } attrs.push_back({std::string(n), std::string(v)}); }
void Node::removeAttr(std::string_view n) { attrs.erase(std::remove_if(attrs.begin(), attrs.end(), [&](auto& a) { return a.first == n; }), attrs.end()); }

Document::Document() = default;
Node* Document::make() { auto n = std::make_unique<Node>(); n->id = next_++; Node* r = n.get(); nodes_[r->id] = std::move(n); return r; }
Node* Document::element(std::string_view tag) { Node* n = make(); n->tag = lower(tag); frames |= n->tag == "iframe"; n->undefined = n->tag.find('-') != std::string::npos && n->tag[0] != '#'; return n; }
Node* Document::text(std::string_view s) { Node* n = make(); n->isText = true; n->data = s; return n; }
Node* Document::attachShadow(Node* n) { if (!n->shadow) { Node* r = element("#shadow-root"); r->host = n; n->shadow = r; hosts.push_back(n); } return n->shadow; }
void Document::assignSlots() {
    for (auto* h : hosts) { std::map<std::string, Node*> s; light(h->shadow, [&](Node* n) { if (n->tag != "slot") return; for (auto* a : n->assigned) a->slot = nullptr; n->assigned.clear(); s.emplace(n->attrOr("name"), n); }); for (auto* c : h->children) { auto i = s.find(c->isText ? "" : c->attrOr("slot")); c->slot = i == s.end() ? nullptr : i->second; if (c->slot) c->slot->assigned.push_back(c); } }
}
void Document::detach(Node* n) { if (!n->parent) return; auto& c = n->parent->children; c.erase(std::remove(c.begin(), c.end(), n), c.end()); n->parent = nullptr; }
void Document::insert(Node* p, Node* c, Node* before) {
    if (c == before || c->holds(p)) return;  // no se permiten ciclos
    detach(c); auto it = before ? std::find(p->children.begin(), p->children.end(), before) : p->children.end();
    p->children.insert(it, c); c->parent = p;
}
void Document::destroy(Node* n) { detach(n); std::vector<uint32_t> ids; each(n, [&](Node* k) { ids.push_back(k->id); if (k->slot) { auto& a = k->slot->assigned; a.erase(std::remove(a.begin(), a.end(), k), a.end()); } for (auto* a : k->assigned) a->slot = nullptr; if (k->shadow) hosts.erase(std::remove(hosts.begin(), hosts.end(), k), hosts.end()); }); for (auto i : ids) nodes_.erase(i); }
Node* Document::find(std::string_view tag) const {
    std::function<Node*(Node*)> f = [&](Node* n) -> Node* { if (n->tag == tag) return n; for (auto* c : n->children) if (auto* r = f(c)) return r; return nullptr; };
    return root ? f(root) : nullptr;
}

struct Builder {
    Document* d; Node* top; std::vector<Node*> stack; bool fragment;
    static w2n_html_cb callbacks() {
        w2n_html_cb cb;
        cb.open = [](void* c, const char* s, size_t n) { auto* b = (Builder*)c; Node* e = b->d->element({s, n}); if (Node* p = b->stack.empty() ? b->top : b->stack.back()) { e->parent = p; p->children.push_back(e); } else b->d->root = e; b->stack.push_back(e); };
        cb.attr = [](void* c, const char* s, size_t n, const char* v, size_t vn) { ((Builder*)c)->stack.back()->attrs.push_back({std::string(s, n), std::string(v, vn)}); };
        cb.text = [](void* c, const char* s, size_t n) { auto* b = (Builder*)c; Node* p = b->stack.empty() ? b->top : b->stack.back(); if (!p) return; Node* t = b->d->text({s, n}); t->parent = p; p->children.push_back(t); };
        cb.close = [](void* c) { ((Builder*)c)->stack.pop_back(); };
        return cb;
    }
};
void Document::parse(std::string_view html) { hosts.clear(); frames = false;
    if (root) destroy(root);
    root = nullptr; Builder b{this, nullptr, {}, false}; auto cb = Builder::callbacks();
    w2n_html_parse(html.data(), html.size(), nullptr, &cb, &b);
    if (!root) { root = element("html"); insert(root, element("head"), nullptr); insert(root, element("body"), nullptr); }
}
void Document::parseFragment(std::string_view html, Node* into) {
    Builder b{this, into, {}, true}; auto cb = Builder::callbacks();
    std::string ctx = into->tag.empty() ? "div" : into->tag;
    w2n_html_parse(html.data(), html.size(), ctx.c_str(), &cb, &b);
}
static void esc(std::string& o, const std::string& s, bool attr) { for (char c : s) { if (c == '&') o += "&amp;"; else if (attr && c == '"') o += "&quot;"; else if (!attr && c == '<') o += "&lt;"; else if (!attr && c == '>') o += "&gt;"; else o += c; } }
static bool isVoid(const std::string& t) { static const char* v[] = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr"}; for (auto* x : v) if (t == x) return true; return false; }
std::string Document::serialize(const Node* n, bool inner) {
    std::string o;
    if (n->isText) { if (n->parent && (n->parent->tag == "script" || n->parent->tag == "style")) o += n->data; else esc(o, n->data, false); return o; }
    if (!inner) { o += "<" + n->tag; for (auto& a : n->attrs) { o += " " + a.first + "=\""; esc(o, a.second, true); o += '"'; } o += ">"; if (isVoid(n->tag)) return o; }
    for (auto* c : n->children) o += serialize(c, false);
    if (!inner) o += "</" + n->tag + ">";
    return o;
}
}  // namespace w2n
