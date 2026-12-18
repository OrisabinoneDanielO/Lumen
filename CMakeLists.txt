cmake_minimum_required(VERSION 3.24)

project(LumenPresenter
    VERSION 0.4.0
    DESCRIPTION "Free, offline, cross-platform worship presentation software"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(LUMEN_BUILD_TESTS "Build the unit and integration tests" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick Sql Network Multimedia Pdf Xml)
# Qt's zip reader (for .pptx files) is private API (see docs/decisions.md).
set(QT_NO_PRIVATE_MODULE_WARNING ON)
# Since Qt 6.9 private modules are packages of their own; before, the
# Qt6::GuiPrivate target came with Gui.
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.9)
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
endif()
# QtDBus is optional (Linux only): the render process uses it to ask the
# desktop to keep the screen on. Without it that part is compiled out.
if(UNIX AND NOT APPLE)
    find_package(Qt6 QUIET OPTIONAL_COMPONENTS DBus)
endif()
qt_standard_project_setup(REQUIRES 6.5)

# Every executable in one folder, so lumen finds lumen-render beside it.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Where an install puts things (packaging/README.md). Windows: everything in
# one folder, as windeployqt expects. macOS: everything inside the app
# bundle. Linux: the usual bin/ and share/ folders.
include(GNUInstallDirs)
set(LUMEN_BUNDLE_NAME "Lumen Presenter")
if(WIN32)
    set(LUMEN_INSTALL_BINDIR .)
    set(LUMEN_INSTALL_DATADIR .)
elseif(APPLE)
    set(LUMEN_INSTALL_BINDIR "${LUMEN_BUNDLE_NAME}.app/Contents/MacOS")
    set(LUMEN_INSTALL_DATADIR "${LUMEN_BUNDLE_NAME}.app/Contents/Resources")
else()
    set(LUMEN_INSTALL_BINDIR ${CMAKE_INSTALL_BINDIR})
    set(LUMEN_INSTALL_DATADIR ${CMAKE_INSTALL_DATADIR}/lumen)
endif()

# Release builds with Visual C++ (the Windows installer) are optimised across
# files (/GL and /LTCG): smaller, faster code for the modest PCs churches
# run. Set before any target, so every Lumen target gets it.
# CMake's Release flags already give /O2 /Ob2 /DNDEBUG.
option(LUMEN_LTO "Whole-program optimisation for Release builds (MSVC)" ON)
if(MSVC AND LUMEN_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT lumen_ipo_supported OUTPUT lumen_ipo_output LANGUAGES CXX)
    if(lumen_ipo_supported)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    else()
        message(STATUS "Whole-program optimisation not available: ${lumen_ipo_output}")
    endif()
endif()

# Shared warning settings for every Lumen target.
add_library(lumen_warnings INTERFACE)
if(MSVC)
    # /Zc:__cplusplus: __cplusplus says C++20 (Qt asks for it too).
    target_compile_options(lumen_warnings INTERFACE /W4 /permissive- /utf-8 /Zc:__cplusplus)
else()
    target_compile_options(lumen_warnings INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_subdirectory(thirdparty)
add_subdirectory(core)
add_subdirectory(tools)
add_subdirectory(app)
add_subdirectory(render)

add_subdirectory(bibles)
# Last, so its install steps (bundling Qt) run after everything is installed.
add_subdirectory(packaging)

if(LUMEN_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test QuickTest)
    add_subdirectory(tests)
endif()
