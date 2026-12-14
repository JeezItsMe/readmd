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

# Tests (off by default; CI turns them on, see .github/workflows/core.yml).
#   cmake -S core -B build/core-tests -DREADMD_BUILD_TESTS=ON
option(READMD_BUILD_TESTS "Build the core tests (run with ctest)" OFF)
option(READMD_FUZZ "Build the libFuzzer target (clang only)" OFF)
option(READMD_SANITIZE "AddressSanitizer + UBSan for the tests (clang/gcc/MSVC)" OFF)
if(READMD_BUILD_TESTS OR READMD_FUZZ)
    if(READMD_SANITIZE)
        if(MSVC)
            set(_san /fsanitize=address)
        else()
            set(_san -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
        endif()
        foreach(_t md4c readmd_core)
            target_compile_options(${_t} PRIVATE ${_san})
        endforeach()
    endif()
endif()
if(READMD_BUILD_TESTS)
    enable_testing()
    foreach(_exe parse_test stress)
        add_executable(readmd_${_exe} tests/${_exe}.cpp tests/check.h)
        target_link_libraries(readmd_${_exe} PRIVATE readmd_core)
        target_include_directories(readmd_${_exe} PRIVATE tests)
        if(READMD_SANITIZE)
            target_compile_options(readmd_${_exe} PRIVATE ${_san})
            if(NOT MSVC)
                target_link_options(readmd_${_exe} PRIVATE ${_san})
            endif()
        endif()
    endforeach()
    add_test(NAME parse COMMAND readmd_parse_test)
    add_test(NAME stress COMMAND readmd_stress)
    # Known bug: UTF-16 files are not decoded (W11-F1 in docs/testing.md).
    # The fix must delete the WILL_FAIL line, or this test reports a failure.
    add_test(NAME utf16 COMMAND readmd_parse_test utf16)
    set_tests_properties(utf16 PROPERTIES WILL_FAIL TRUE)
endif()
if(READMD_FUZZ)
    add_executable(readmd_fuzz_parse tests/fuzz_parse.cpp tests/check.h)
    target_link_libraries(readmd_fuzz_parse PRIVATE readmd_core)
    target_include_directories(readmd_fuzz_parse PRIVATE tests)
    target_compile_options(readmd_fuzz_parse PRIVATE -fsanitize=fuzzer ${_san})
    target_link_options(readmd_fuzz_parse PRIVATE -fsanitize=fuzzer ${_san})
    # libFuzzer needs the instrumentation in the code under test as well.
    foreach(_t md4c readmd_core)
        target_compile_options(${_t} PRIVATE -fsanitize=fuzzer-no-link)
    endforeach()
endif()
