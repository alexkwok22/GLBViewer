#!/bin/sh
# Cross-compile GLBViewer.exe for Windows x64 from Linux/macOS with zig.
# On Windows, use build.bat (MSVC) or the same zig command.
set -e
ZIG=${ZIG:-zig}
mkdir -p dist
$ZIG rc res/app.rc res/app.res
$ZIG c++ -target x86_64-windows-gnu -std=c++17 -Os -DNDEBUG \
  -I third_party -I src \
  src/main_win32.cpp src/model.cpp res/app.res \
  -o dist/GLBViewer.exe \
  -lopengl32 -lgdi32 -luser32 -lshell32 -lcomdlg32 -lcomctl32 -lole32 -lpsapi -ladvapi32 \
  -Wl,--subsystem,windows -Wl,--gc-sections -s
ls -lh dist/GLBViewer.exe
