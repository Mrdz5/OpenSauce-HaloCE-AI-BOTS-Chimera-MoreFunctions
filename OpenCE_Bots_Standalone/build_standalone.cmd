@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio 12.0\VC\vcvarsall.bat" x86
if errorlevel 1 exit /b %errorlevel%

cd /d "%~dp0"
if not exist bin mkdir bin

set CL=/D_CRT_SECURE_NO_WARNINGS /D_USRDLL /DWIN32 /D_WINDOWS
set COMMON=/nologo /MT /O2 /EHsc /W3 /I src\core /I src\engine /I third_party\lua54

echo === opence_bots.dll ===
cl %COMMON% /LD src\core\log.cpp src\core\settings.cpp src\core\campaign.cpp src\core\script.cpp src\core\menu.cpp src\core\dllmain.cpp src\engine\halo_resolve.cpp third_party\lua54\*.c /link /OUT:bin\opence_bots.dll user32.lib gdi32.lib version.lib advapi32.lib
if errorlevel 1 exit /b %errorlevel%

echo === version.dll (proxy) ===
cl %COMMON% /LD src\proxy\version_proxy.cpp /link /DEF:src\proxy\version.def /OUT:bin\version.dll user32.lib advapi32.lib
if errorlevel 1 exit /b %errorlevel%

echo === dsound.dll (proxy, primary loader) ===
cl %COMMON% /LD src\proxy\dsound_proxy.cpp /link /DEF:src\proxy\dsound.def /OUT:bin\dsound.dll user32.lib advapi32.lib
if errorlevel 1 exit /b %errorlevel%

echo === done ===
dir bin
exit /b 0
