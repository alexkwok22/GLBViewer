#!/bin/sh
# Cross-compile GLBThumbnail.dll for Windows x64 with zig.
set -e
ZIG=${ZIG:-zig}
mkdir -p dist
$ZIG c++ -target x86_64-windows-gnu -std=c++17 -Os -DNDEBUG -shared \
  -I third_party -I src \
  src/thumb_provider_win32.cpp src/thumb_render.cpp src/model.cpp res/GLBThumbnail.def \
  -o dist/GLBThumbnail.dll \
  -lole32 -lshell32 -lshlwapi -ladvapi32 -lgdi32 -luser32 -luuid -s
cp install_thumbnail.bat uninstall_thumbnail.bat dist/
ls -lh dist/GLBThumbnail.dll
