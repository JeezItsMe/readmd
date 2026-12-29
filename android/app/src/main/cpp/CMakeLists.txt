# The native library inside the APK: the shared ReadMD core plus its JNI bridge.
cmake_minimum_required(VERSION 3.20)
project(readmd_android LANGUAGES C CXX)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../../../../core readmd_core)

add_library(readmd SHARED readmd_jni.cpp crash.cpp)
target_link_libraries(readmd PRIVATE readmd_core ${CMAKE_DL_LIBS})
target_compile_options(readmd PRIVATE -Wall -Wextra)
