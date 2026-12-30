# ReadMD for Linux: GTK 4 app on the shared core. Ubuntu 24.04 is the first target.
cmake_minimum_required(VERSION 3.20)
project(ReadMD VERSION 1.1.1 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(READMD_REPORT_URL "https://report.readmd.org/v1/report" CACHE STRING "Where Send posts a report")

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk4>=4.14 gtk4-unix-print gio-unix-2.0 libsoup-3.0 fontconfig)

set(READMD_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
add_subdirectory(${READMD_ROOT}/core ${CMAKE_CURRENT_BINARY_DIR}/core)

# Everything that needs no window, shared with the tests.
add_library(readmd_view STATIC src/view.cpp src/document_file.cpp)
target_include_directories(readmd_view PUBLIC src)
target_link_libraries(readmd_view PUBLIC readmd_core PkgConfig::GTK)
target_compile_options(readmd_view PRIVATE -Wall -Wextra)

add_executable(readmd
    src/main.cpp src/window.cpp src/settings.cpp src/print.cpp src/feedback.cpp)
target_link_libraries(readmd PRIVATE readmd_view ${CMAKE_DL_LIBS})
target_compile_options(readmd PRIVATE -Wall -Wextra)
target_compile_definitions(readmd PRIVATE
    READMD_VERSION="${PROJECT_VERSION}"
    READMD_REPORT_URL="${READMD_REPORT_URL}"
    READMD_SOURCE_FONTS="${READMD_ROOT}/core/fonts")

option(READMD_BUILD_TESTS "Build the view tests (run with ctest)" OFF)
if(READMD_BUILD_TESTS)
    enable_testing()
    add_executable(readmd_view_test tests/view_test.cpp)
    target_link_libraries(readmd_view_test PRIVATE readmd_view)
    add_test(NAME view COMMAND readmd_view_test)
endif()

include(GNUInstallDirs)
install(TARGETS readmd RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.readmd.ReadMD.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/org.readmd.ReadMD.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES ${READMD_ROOT}/branding/icon.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
    RENAME org.readmd.ReadMD.svg)
# The icon of Markdown files. The MIME entry names it, so the desktop theme's own
# text/markdown icon does not win.
install(FILES data/org.readmd.ReadMD.mime.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages
    RENAME org.readmd.ReadMD.xml)
install(FILES ${READMD_ROOT}/branding/file-icon.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/mimetypes
    RENAME org.readmd.ReadMD-markdown.svg)
foreach(size 16 24)
    install(FILES ${READMD_ROOT}/branding/file-icon-${size}.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/mimetypes
        RENAME org.readmd.ReadMD-markdown.svg)
endforeach()
install(DIRECTORY ${READMD_ROOT}/core/fonts/ DESTINATION ${CMAKE_INSTALL_DATADIR}/readmd/fonts)
install(FILES ${READMD_ROOT}/LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/readmd RENAME copyright)

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME readmd)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A free, open-source Markdown reader")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Rays Studio <hello@readmd.org>")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://readmd.org")
set(CPACK_DEBIAN_PACKAGE_SECTION text)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
include(CPack)
