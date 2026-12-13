# ReadMD shared core: md4c + our document model.
# Built as a static library and linked into each platform app.
cmake_minimum_required(VERSION 3.20)
project(readmd_core LANGUAGES C CXX)

# md4c, our pinned copy (see third_party/md4c/VERSION.txt).
add_library(md4c STATIC third_party/md4c/md4c.c)
target_include_directories(md4c PUBLIC third_party/md4c)
target_compile_definitions(md4c PRIVATE MD4C_USE_UTF8)
if(MSVC)
    # Third-party code: keep its warnings out of our build output.
    target_compile_options(md4c PRIVATE /W1 /utf-8)
endif()

add_library(readmd_core STATIC
    src/document.cpp
    include/readmd/document.h
    include/readmd/theme.h
)
target_include_directories(readmd_core PUBLIC include)
target_link_libraries(readmd_core PRIVATE md4c)
target_compile_features(readmd_core PUBLIC cxx_std_17)
set_target_properties(readmd_core PROPERTIES CXX_EXTENSIONS OFF)

# Project C++ rules: C++17, no exceptions, no RTTI.
if(MSVC)
    target_compile_options(readmd_core PUBLIC /GR- /EHs-c- /utf-8 /permissive-)
    target_compile_definitions(readmd_core PUBLIC _HAS_EXCEPTIONS=0)
    target_compile_options(readmd_core PRIVATE /W4)
else()
    target_compile_options(readmd_core PUBLIC -fno-exceptions -fno-rtti)
    target_compile_options(readmd_core PRIVATE -Wall -Wextra)
endif()
