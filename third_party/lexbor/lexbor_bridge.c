/* Única unidad de compilación que ve lexbor completo. */
#include "lexbor_single.h"
#include "lexbor_bridge.h"
#include <string.h>

static void walk_children(lxb_dom_node_t *parent, const w2n_html_cb *cb, void *ctx);

static void walk(lxb_dom_node_t *n, const w2n_html_cb *cb, void *ctx) {
    if (n->type == LXB_DOM_NODE_TYPE_TEXT) {
        lexbor_str_t *s = &lxb_dom_interface_character_data(n)->data;
        cb->text(ctx, (const char *)s->data, s->length);
    } else if (n->type == LXB_DOM_NODE_TYPE_ELEMENT) {
        lxb_dom_element_t *el = lxb_dom_interface_element(n);
        size_t len, vlen;
        const lxb_char_t *name = lxb_dom_element_local_name(el, &len);
        cb->open(ctx, (const char *)name, len);
        for (lxb_dom_attr_t *a = lxb_dom_element_first_attribute(el); a; a = lxb_dom_element_next_attribute(a)) {
            const lxb_char_t *an = lxb_dom_attr_qualified_name(a, &len);
            const lxb_char_t *av = lxb_dom_attr_value(a, &vlen);
            cb->attr(ctx, (const char *)an, len, av ? (const char *)av : "", av ? vlen : 0);
        }
        walk_children(n, cb, ctx);
        cb->close(ctx);
    }
}

static void walk_children(lxb_dom_node_t *parent, const w2n_html_cb *cb, void *ctx) {
    for (lxb_dom_node_t *c = parent->first_child; c; c = c->next) walk(c, cb, ctx);
}

int w2n_html_parse(const char *src, size_t len, const char *fragment_tag, const w2n_html_cb *cb, void *ctx) {
    lxb_html_document_t *doc = lxb_html_document_create();
    if (!doc) return 1;
    int rc = 1;
    if (!fragment_tag) {
        if (lxb_html_document_parse(doc, (const lxb_char_t *)src, len) == LXB_STATUS_OK) {
            walk_children(lxb_dom_interface_node(doc), cb, ctx);
            rc = 0;
        }
    } else {
        lxb_dom_element_t *el = lxb_dom_document_create_element(lxb_dom_interface_document(doc),
            (const lxb_char_t *)fragment_tag, strlen(fragment_tag), NULL);
        lxb_dom_node_t *frag = el ? lxb_html_document_parse_fragment(doc, el, (const lxb_char_t *)src, len) : NULL;
        if (frag) { walk_children(frag, cb, ctx); rc = 0; }
    }
    lxb_html_document_destroy(doc);
    return rc;
}

int w2n_css_tokenize(const char *src, size_t len, w2n_css_cb cb, void *ctx) {
    lxb_css_syntax_tokenizer_t *tkz = lxb_css_syntax_tokenizer_create();
    if (lxb_css_syntax_tokenizer_init(tkz) != LXB_STATUS_OK) { lxb_css_syntax_tokenizer_destroy(tkz); return 1; }
    lxb_css_syntax_tokenizer_buffer_set(tkz, (const lxb_char_t *)src, len);
    int rc = 0;
    for (;;) {
        lxb_css_syntax_token_t *t = lxb_css_syntax_token(tkz);
        if (!t) { rc = 1; break; }
        if (t->type == LXB_CSS_SYNTAX_TOKEN__EOF) break;
        int type = 0, flags = 0; double num = 0; const char *s = ""; size_t n = 0; char buf[8];
        #define STR(k, ty) type = ty; s = (const char *)t->types.k.data; n = t->types.k.length; break
        switch (t->type) {
            case LXB_CSS_SYNTAX_TOKEN_IDENT: STR(ident, W2N_T_IDENT);
            case LXB_CSS_SYNTAX_TOKEN_FUNCTION: STR(function, W2N_T_FUNC);
            case LXB_CSS_SYNTAX_TOKEN_AT_KEYWORD: STR(at_keyword, W2N_T_AT);
            case LXB_CSS_SYNTAX_TOKEN_HASH: STR(hash, W2N_T_HASH);
            case LXB_CSS_SYNTAX_TOKEN_STRING: STR(string, W2N_T_STRING);
            case LXB_CSS_SYNTAX_TOKEN_URL: STR(url, W2N_T_URL);
            case LXB_CSS_SYNTAX_TOKEN_WHITESPACE: type = W2N_T_WS; break;
            case LXB_CSS_SYNTAX_TOKEN_COMMENT: break;
            case LXB_CSS_SYNTAX_TOKEN_DIMENSION:
                num = t->types.dimension.num.num;
                flags = (t->types.dimension.num.is_float ? 1 : 0) | (t->types.dimension.num.have_sign ? 2 : 0);
                type = W2N_T_DIM; s = (const char *)t->types.dimension.str.data; n = t->types.dimension.str.length; break;
            case LXB_CSS_SYNTAX_TOKEN_NUMBER:
            case LXB_CSS_SYNTAX_TOKEN_PERCENTAGE:
                num = t->types.number.num;
                flags = (t->types.number.is_float ? 1 : 0) | (t->types.number.have_sign ? 2 : 0);
                type = t->type == LXB_CSS_SYNTAX_TOKEN_NUMBER ? W2N_T_NUM : W2N_T_PCT; break;
            case LXB_CSS_SYNTAX_TOKEN_DELIM:
                type = W2N_T_DELIM; buf[0] = t->types.delim.character < 128 ? (char)t->types.delim.character : '?'; s = buf; n = 1; break;
            case LXB_CSS_SYNTAX_TOKEN_COLON: type = W2N_T_COLON; break;
            case LXB_CSS_SYNTAX_TOKEN_SEMICOLON: type = W2N_T_SEMI; break;
            case LXB_CSS_SYNTAX_TOKEN_COMMA: type = W2N_T_COMMA; break;
            case LXB_CSS_SYNTAX_TOKEN_LS_BRACKET: type = W2N_T_LBRACKET; break;
            case LXB_CSS_SYNTAX_TOKEN_RS_BRACKET: type = W2N_T_RBRACKET; break;
            case LXB_CSS_SYNTAX_TOKEN_L_PARENTHESIS: type = W2N_T_LPAREN; break;
            case LXB_CSS_SYNTAX_TOKEN_R_PARENTHESIS: type = W2N_T_RPAREN; break;
            case LXB_CSS_SYNTAX_TOKEN_LC_BRACKET: type = W2N_T_LBRACE; break;
            case LXB_CSS_SYNTAX_TOKEN_RC_BRACKET: type = W2N_T_RBRACE; break;
            case LXB_CSS_SYNTAX_TOKEN_CDO: case LXB_CSS_SYNTAX_TOKEN_CDC: break;
            default: type = W2N_T_BAD; break;
        }
        #undef STR
        if (type) cb(ctx, type, num, flags, s, n);
        lxb_css_syntax_token_consume(tkz);
    }
    lxb_css_syntax_tokenizer_destroy(tkz);
    return rc;
}
