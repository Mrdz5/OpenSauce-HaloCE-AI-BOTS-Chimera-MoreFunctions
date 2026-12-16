@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio 12.0\VC\vcvarsall.bat" x86
if errorlevel 1 exit /b %errorlevel%

set "CL=/D_CRTIMP=__declspec(dllimport)"
set "LIB=C:\Program Files (x86)\boost\boost_1_55_0\stage\lib;%LIB%"

set "SOLUTION=%~1"
if "%SOLUTION%"=="" set "SOLUTION=%~dp0OpenSauce\OpenSauce_Pc.sln"
set "CONFIGURATION=%~2"
if "%CONFIGURATION%"=="" set "CONFIGURATION=Release"
set "PLATFORM=%~3"
if "%PLATFORM%"=="" set "PLATFORM=Win32"

"C:\Program Files (x86)\MSBuild\12.0\Bin\MSBuild.exe" "%SOLUTION%" /t:Build /p:Configuration=%CONFIGURATION% /p:Platform=%PLATFORM% /v:minimal /nologo /m:1
exit /b %errorlevel%
