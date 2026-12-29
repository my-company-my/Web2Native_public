/* Web2Native: JavaScript que w2n package compila con anticipación (cli/aot.cpp) y que enlaza con la app. */
#ifndef W2N_JS_AOT_H
#define W2N_JS_AOT_H
#include "../third_party/quickjs/aot/aot.h"
typedef struct W2nAotUnit {
    const char* key;         /* aotKey() */
    const void* code;        /* JS_WriteObject() */
    unsigned size;
    const JSAotEntry* table; /* código máquina de cada función */
    int count;
} W2nAotUnit;
#ifdef __cplusplus
#include <string>
namespace w2n {
/* texto que se compila para una función creada a partir de texto: el mismo que usa new Function() */
inline std::string aotFunction(const std::string& params, const std::string& body) { return "(function anonymous(" + params + "\n) {\n" + body + "\n})"; }
}
#endif
#endif
