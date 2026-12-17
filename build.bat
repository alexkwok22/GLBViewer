@echo off
rem Build GLBViewer.exe with MSVC. Run from a Developer Command Prompt.
setlocal
if not exist dist mkdir dist
rc /nologo /fo res\app.res res\app.rc || exit /b 1
cl /nologo /std:c++17 /O2 /EHsc /MT /DNDEBUG /I third_party /I src ^
  src\main_win32.cpp src\model.cpp res\app.res ^
  /Fe:dist\GLBViewer.exe /link /SUBSYSTEM:WINDOWS ^
  opengl32.lib gdi32.lib user32.lib shell32.lib comdlg32.lib comctl32.lib ole32.lib psapi.lib advapi32.lib
if errorlevel 1 exit /b 1
dir dist\GLBViewer.exe
