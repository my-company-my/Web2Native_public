# Convierte un archivo en un arreglo de C++.
file(READ ${IN} HEX HEX)
if(EMPTY)  # --js-aot-only: el código ya está compilado
  set(HEX "")
endif()
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "'\\\\x\\1'," BYTES "${HEX}")
file(WRITE ${OUT} "#include \"${CMAKE_CURRENT_LIST_DIR}/../core/js.h\"\nnamespace w2n { extern const char* const ${VAR}; extern const size_t ${VAR}Len; static const char data[] = {${BYTES}0}; const char* const ${VAR} = data; const size_t ${VAR}Len = sizeof(data) - 1; }\n")
