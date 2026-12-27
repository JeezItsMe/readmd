# ReadMD for Linux: GTK 4 app on the shared core. Ubuntu 24.04 is the first target.
cmake_minimum_required(VERSION 3.20)
project(ReadMD VERSION 0.1.0 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk4>=4.14)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../core ${CMAKE_CURRENT_BINARY_DIR}/core)

add_executable(readmd src/main.cpp)
target_link_libraries(readmd PRIVATE readmd_core PkgConfig::GTK)
target_compile_options(readmd PRIVATE -Wall -Wextra)
target_compile_definitions(readmd PRIVATE READMD_VERSION="${PROJECT_VERSION}")

include(GNUInstallDirs)
install(TARGETS readmd RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
