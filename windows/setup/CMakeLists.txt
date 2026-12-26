# ReadMD-Setup.exe: one 32-bit installer that carries both builds of ReadMD.exe.
# windows/build-setup.ps1 builds everything in the right order.
cmake_minimum_required(VERSION 3.20)

cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(ReadMDSetup CXX)

string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
string(REGEX REPLACE "/GR( |$)" "\\1" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Build the installer with MSVC for 32-bit (-A Win32), so it runs on every Windows.")
endif()

set(READMD_X64 "" CACHE FILEPATH "Built 64-bit ReadMD.exe")
set(READMD_X86 "" CACHE FILEPATH "Built 32-bit ReadMD.exe")
if(NOT EXISTS "${READMD_X64}" OR NOT EXISTS "${READMD_X86}")
    message(FATAL_ERROR "Pass -DREADMD_X64=... and -DREADMD_X86=... (both built ReadMD.exe files).")
endif()
file(TO_CMAKE_PATH "${READMD_X64}" READMD_X64_PATH)
file(TO_CMAKE_PATH "${READMD_X86}" READMD_X86_PATH)
set(SETUP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../res/setup.ico")
set(VERSION_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/../src/version.h")

# One text file with the licences of ReadMD and of the code inside it.
set(LICENSES_PATH "${CMAKE_CURRENT_BINARY_DIR}/LICENSES.txt")
set(licenses "")
foreach(part LICENSE-EXCEPTION.md core/third_party/md4c/LICENSE LICENSE)
    set(path "${CMAKE_CURRENT_SOURCE_DIR}/../../${part}")
    file(READ "${path}" text)
    string(APPEND licenses "===== ${part} =====\n\n${text}\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
endforeach()
file(WRITE "${LICENSES_PATH}" "${licenses}")

configure_file(setup.rc.in setup.rc @ONLY)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/setup.rc" PROPERTIES
    OBJECT_DEPENDS "${READMD_X64_PATH};${READMD_X86_PATH};${SETUP_ICON};${LICENSES_PATH}")

add_executable(ReadMD-Setup WIN32
    setup.cpp
    ../src/assoc.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/setup.rc"
    setup.manifest
)
target_link_libraries(ReadMD-Setup PRIVATE shell32 user32 gdi32 ole32 advapi32 uuid)
target_compile_features(ReadMD-Setup PRIVATE cxx_std_17)
target_compile_definitions(ReadMD-Setup PRIVATE
    _WIN32_WINNT=0x0601 WINVER=0x0601 NTDDI_VERSION=0x06010000
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _HAS_EXCEPTIONS=0
)
target_compile_options(ReadMD-Setup PRIVATE /W4 /permissive- /utf-8 /GR- /EHs-c-)
# /DEPENDENTLOADFLAG: load DLLs from System32 only, never from the Downloads folder.
target_link_options(ReadMD-Setup PRIVATE
    /DEPENDENTLOADFLAG:0x800
    $<$<CONFIG:Release,MinSizeRel>:/OPT:REF /OPT:ICF>
)
