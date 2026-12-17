@echo off
rem Unregister GLBThumbnail.dll for the current user.
setlocal
set "DLL=%~dp0GLBThumbnail.dll"
%SystemRoot%\System32\regsvr32.exe /s /u "%DLL%"
echo Unregistered. Restart Explorer (or sign out) before deleting the DLL.
pause
