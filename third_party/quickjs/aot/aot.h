/* Web2Native: ahead of time compilation of QuickJS bytecode to C.
 *
 * 1. js_aot_generate() reads a script written with JS_WriteObject() and prints
 *    one C function per JS function.
 * 2. The C files include quickjs.c (W2N_AOT_DEFS) and aot_rt.h, and are
 *    compiled with the program.
 * 3. js_aot_bind() before JS_ReadObject() connects the functions of the same
 *    script with their machine code. A function without machine code is
 *    interpreted, so a mix of both is always valid.
 */
#ifndef W2N_AOT_H
#define W2N_AOT_H
#include <stddef.h>
#include <stdint.h>
#include "../quickjs.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct JSAotFrame JSAotFrame;
typedef int JSAotFunc(JSContext *ctx, JSAotFrame *f);
typedef struct JSAotEntry {
    JSAotFunc *fn; /* NULL: interpreted */
    int ic_count;
    int source_pos, source_len; /* text of the function in the script */
} JSAotEntry;
typedef void JSAotReadFunc(JSContext *ctx, void *b, int index, void *opaque);

/* source: text of the script for Function.prototype.toString(), or NULL. It
   must live as long as the runtime */
void js_aot_bind(JSRuntime *rt, const JSAotEntry *table, int len, const char *source);
/* changes the name of a module before its imports are resolved */
int js_aot_set_module_name(JSContext *ctx, JSModuleDef *m, const char *name);

/* js_aot_generate() calls write() with one complete C function each time, and with
   the table at the end:
   JS_AOT_FAST: functions with loops. For speed.
   JS_AOT_SMALL: the other functions. For a file with AOT_SMALL defined before aot_rt.h.
   JS_AOT_TABLE: static const JSAotEntry <prefix>table[] */
enum { JS_AOT_FAST, JS_AOT_SMALL, JS_AOT_TABLE };
typedef struct JSAotOptions {
    const char *prefix; /* of the names of the C functions */
    const char *source; /* text of the script, or NULL */
    size_t source_len;
    void (*write)(void *opaque, int kind, const char *buf, size_t len);
    /* tells that a function compiles text when it runs, or NULL. what: "eval"... */
    void (*dynamic)(void *opaque, const char *what, const char *file, int line, int col);
    void *opaque;
} JSAotOptions;
/* buf: script of JS_WriteObject() with its source. The same script written with
   JS_WRITE_OBJ_STRIP_SOURCE is valid with the table. Returns the number of
   functions or -1. */
int js_aot_generate(JSContext *ctx, const uint8_t *buf, size_t len, const JSAotOptions *opt);
#ifdef __cplusplus
}
#endif
#endif
