@echo off
rem Build GLBThumbnail.dll (Explorer thumbnail provider) with MSVC x64.
rem Run from "x64 Native Tools Command Prompt for VS".
setlocal
if not exist dist mkdir dist
cl /nologo /std:c++17 /O2 /EHsc /MT /DNDEBUG /LD /I third_party /I src ^
  src\thumb_provider_win32.cpp src\thumb_render.cpp src\model.cpp ^
  /Fe:dist\GLBThumbnail.dll /link /DEF:res\GLBThumbnail.def ^
  ole32.lib shell32.lib shlwapi.lib advapi32.lib gdi32.lib user32.lib
if errorlevel 1 exit /b 1
copy /y install_thumbnail.bat dist\ >nul
copy /y uninstall_thumbnail.bat dist\ >nul
dir dist\GLBThumbnail.dll
