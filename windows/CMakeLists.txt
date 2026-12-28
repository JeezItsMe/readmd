# ReadMD for Windows: a single ReadMD.exe, Windows 7 SP1 through 11.
# Build commands are in CONTRIBUTING.md.
cmake_minimum_required(VERSION 3.20)

# Static C runtime (/MT, /MTd): no Visual C++ redistributable needed.
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(ReadMD LANGUAGES C CXX)

# Drop CMake's default /EHsc and /GR; the core adds /EHs-c- and /GR-.
string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
string(REGEX REPLACE "/GR( |$)" "\\1" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")

if(NOT MSVC)
    message(FATAL_ERROR "ReadMD for Windows is built with MSVC (Visual Studio 2022 Build Tools).")
endif()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../core ${CMAKE_CURRENT_BINARY_DIR}/core)

add_executable(ReadMD WIN32
    src/main.cpp
    src/view.cpp
    src/print.cpp
    src/view.h
    src/assoc.cpp
    src/assoc.h
    src/feedback.cpp
    src/feedback.h
    src/readmd.rc
    src/app.manifest
)
target_link_libraries(ReadMD PRIVATE readmd_core d2d1 dwrite windowscodecs comdlg32 shell32 user32 gdi32 ole32 advapi32 uuid winhttp)
target_compile_features(ReadMD PRIVATE cxx_std_17)
set_target_properties(ReadMD PROPERTIES CXX_EXTENSIONS OFF)

target_compile_definitions(ReadMD PRIVATE
    _WIN32_WINNT=0x0601      # Windows 7
    WINVER=0x0601
    NTDDI_VERSION=0x06010000
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
)
# /GR- /EHs-c- _HAS_EXCEPTIONS=0 come from readmd_core (PUBLIC).
# Frame pointers (/Oy-) give a crash report a usable call stack on x86, and the
# .pdb (kept by us, not shipped) turns its offsets back into source lines.
target_compile_options(ReadMD PRIVATE /W4 /permissive- /utf-8 $<$<EQUAL:${CMAKE_SIZEOF_VOID_P},4>:/Oy-> $<$<CONFIG:Release>:/Zi>)
target_link_options(ReadMD PRIVATE
    $<$<CONFIG:Release,MinSizeRel>:/OPT:REF /OPT:ICF>
    $<$<CONFIG:Release>:/DEBUG /PDBALTPATH:ReadMD.pdb>
)
