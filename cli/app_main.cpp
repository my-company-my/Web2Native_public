// Web2Native — ejecutable de una app empaquetada con su JavaScript en código máquina. Solo abre su app.w2n.
#include <iostream>
#include "../core/app.h"
#include "self.h"
int main(int argc, char** argv) {
    std::string pack = ownPack(), err; w2n::AppConfig cfg;
#ifndef W2N_HAS_UI
    if (argc > 1) pack = argv[1];
#endif
    if (pack.empty()) err = "falta app.w2n"; else if (w2n::openApp(pack, "", cfg, err)) {
#ifdef W2N_HAS_UI
        return w2n::runNativeApp(cfg);
#else
        err = "esta compilación no tiene interfaz nativa";
#endif
    }
    std::cerr << "w2n: " << err << "\n"; return 1;
}
