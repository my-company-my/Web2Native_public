# Biblioteca JNI de Android: libweb2native.so
add_library(web2native SHARED backends/android/jni_backend.cpp)
target_link_libraries(web2native PRIVATE w2n_core log android)
