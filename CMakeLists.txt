# SPDX-License-Identifier: GPL-3.0-or-later
# GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus

cmake_minimum_required(VERSION 3.16)
project(GoodNewsScreenSaver VERSION 1.8.3 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(GoodNewsScreenSaver WIN32
    src/main.cpp
    src/util.cpp
    src/lang.cpp
    src/settings.cpp
    src/feeds.cpp
    src/news.cpp
    src/news_view.cpp
    src/saver.cpp
    src/config_dialog.cpp
    third_party/qrcodegen/qrcodegen.cpp
    src/GoodNewsScreenSaver.rc
)

# The language files are embedded into the resources: rebuild them when they change.
file(GLOB LANG_FILES "${CMAKE_SOURCE_DIR}/lang/*.txt")
set_source_files_properties(src/GoodNewsScreenSaver.rc PROPERTIES
    OBJECT_DEPENDS "${LANG_FILES};${CMAKE_SOURCE_DIR}/src/GoodNewsScreenSaver.manifest")
target_include_directories(GoodNewsScreenSaver PRIVATE src)

target_compile_definitions(GoodNewsScreenSaver PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0A00 WINVER=0x0A00)
target_link_libraries(GoodNewsScreenSaver PRIVATE d2d1 dwrite winhttp xmllite shlwapi uxtheme comctl32 comdlg32 winmm
    ole32 shell32)

# A screen saver is an .exe with the extension .scr
set_target_properties(GoodNewsScreenSaver PROPERTIES SUFFIX ".scr")

if(MSVC)
    target_compile_options(GoodNewsScreenSaver PRIVATE /W4 /utf-8)
    target_link_options(GoodNewsScreenSaver PRIVATE /MANIFEST:NO)   # manifest comes from the .rc file
    set_property(TARGET GoodNewsScreenSaver PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    target_compile_options(GoodNewsScreenSaver PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
    target_link_options(GoodNewsScreenSaver PRIVATE -municode -static -static-libgcc -static-libstdc++)
endif()
