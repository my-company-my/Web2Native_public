# Proyecto de iOS generado por: w2n package --target ios
# Uso: cmake -G Xcode -B build -DCMAKE_SYSTEM_NAME=iOS && open build/@TARGET@.xcodeproj
cmake_minimum_required(VERSION 3.20)
project(@TARGET@ LANGUAGES C CXX OBJCXX)
set(CMAKE_OSX_DEPLOYMENT_TARGET 17.0)
# main.mm también incluye los encabezados del núcleo, que piden C++20. Lo que fija el CMakeLists de Web2Native no llega a esta carpeta.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
set(W2N_SYSTEM_JS @JS_SYSTEM@ CACHE BOOL "" FORCE)
set(W2N_AOT_DIR "@AOT_DIR@" CACHE PATH "" FORCE)
add_subdirectory("@W2N_ROOT@" web2native)
add_executable(@TARGET@ MACOSX_BUNDLE main.mm app.w2n)
set_source_files_properties(app.w2n PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
target_link_libraries(@TARGET@ PRIVATE w2n_apple "-ObjC")
target_compile_options(@TARGET@ PRIVATE -fobjc-arc)
set_target_properties(@TARGET@ PROPERTIES
  MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist
  XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "@ID@"
  XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
  XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic)
