/* Puente mínimo entre lexbor (C, un solo archivo) y el núcleo C++ de Web2Native. */
#ifndef W2N_LEXBOR_BRIDGE_H
#define W2N_LEXBOR_BRIDGE_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Recorrido del árbol HTML5 que produce lexbor. */
typedef struct {
    void (*open)(void *ctx, const char *name, size_t n);
    void (*attr)(void *ctx, const char *name, size_t n, const char *val, size_t vn);
    void (*text)(void *ctx, const char *s, size_t n);
    void (*close)(void *ctx);
} w2n_html_cb;
/* fragment_tag = NULL: documento completo. Si no, analiza un fragmento en ese contexto. */
int w2n_html_parse(const char *src, size_t len, const char *fragment_tag, const w2n_html_cb *cb, void *ctx);

enum { W2N_T_IDENT = 1, W2N_T_FUNC, W2N_T_AT, W2N_T_HASH, W2N_T_STRING, W2N_T_URL, W2N_T_WS,
       W2N_T_DIM, W2N_T_DELIM, W2N_T_NUM, W2N_T_PCT, W2N_T_COLON, W2N_T_SEMI, W2N_T_COMMA,
       W2N_T_LBRACKET, W2N_T_RBRACKET, W2N_T_LPAREN, W2N_T_RPAREN, W2N_T_LBRACE, W2N_T_RBRACE, W2N_T_BAD };
/* flags: bit 0 = tiene decimales, bit 1 = tiene signo. raw = texto original del token. */
typedef void (*w2n_css_cb)(void *ctx, int type, double num, int flags, const char *s, size_t n);
int w2n_css_tokenize(const char *src, size_t len, w2n_css_cb cb, void *ctx);
#ifdef __cplusplus
}
#endif
#endif
