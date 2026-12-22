#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# GoodNewsScreenSaver - cross-build with MinGW-w64 on Linux: ./build_mingw.sh  ->  bin/x64
# (releases are 64-bit only; ./build_mingw.sh x86 additionally builds bin/x86)
set -e
cd "$(dirname "$0")"

SRC="main.cpp util.cpp lang.cpp settings.cpp feeds.cpp news.cpp news_view.cpp saver.cpp config_dialog.cpp ../third_party/qrcodegen/qrcodegen.cpp"
FLAGS="-std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -municode -mwindows -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00"
LIBS="-ld2d1 -ldwrite -lwinhttp -lxmllite -lshlwapi -luxtheme -lcomctl32 -lcomdlg32 -lwinmm -lole32 -lshell32 -lgdi32 -luser32 -ladvapi32"

build() {
    arch=$1; prefix=$2
    mkdir -p "bin/$arch"
    out="../bin/$arch"
    (cd src &&
        $prefix-windres -O coff -i GoodNewsScreenSaver.rc -o "../bin/$arch/res.o" &&
        $prefix-g++ $FLAGS $SRC "../bin/$arch/res.o" -o "$out/GoodNewsScreenSaver.scr" \
            -static -static-libgcc -static-libstdc++ $LIBS &&
        $prefix-strip "$out/GoodNewsScreenSaver.scr")
    rm -f "bin/$arch/res.o"
    echo "built bin/$arch/GoodNewsScreenSaver.scr"
}

build x64 x86_64-w64-mingw32
if [ "$1" = "x86" ]; then build x86 i686-w64-mingw32; fi
