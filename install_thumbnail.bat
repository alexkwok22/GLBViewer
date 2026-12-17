@echo off
rem Register GLBThumbnail.dll for the current user (no admin needed).
rem Keep the DLL in this folder afterwards: Explorer loads it from here.
setlocal
set "DLL=%~dp0GLBThumbnail.dll"
if not exist "%DLL%" (echo GLBThumbnail.dll not found next to this script. & pause & exit /b 1)
%SystemRoot%\System32\regsvr32.exe /s "%DLL%"
if errorlevel 1 (echo Registration failed. & pause & exit /b 1)
echo Registered. Thumbnails appear for new or changed .glb files.
echo To refresh existing ones: Disk Cleanup ^> Thumbnails, or restart Explorer.
pause
