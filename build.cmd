@echo off
rem Builds dist\plugins\!!OneBind.asi and dist\scripts\OneBind.luau.
rem Needs Visual Studio's C++ tools, and VISE_SDK set to the folder that holds vise.h.
setlocal
cd /d "%~dp0"
if not defined VISE_SDK echo Set VISE_SDK to the folder that holds vise.h.& exit /b 1
for %%d in (dist\plugins dist\scripts .build) do if not exist %%d mkdir %%d
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio's C++ tools were not found.& exit /b 1
call "%VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul || exit /b 1
rc /nologo /fo .build\onebind.res src\onebind.rc || exit /b 1
cl /nologo /std:c++17 /O2 /MT /EHsc /W3 /wd4244 /wd4267 /D_CRT_SECURE_NO_WARNINGS "/I%VISE_SDK%" /LD src\onebind.cpp /Fo.build\onebind.obj /link user32.lib gdi32.lib winhttp.lib dwmapi.lib .build\onebind.res /IMPLIB:.build\onebind.lib "/OUT:dist\plugins\!!OneBind.asi" || exit /b 1
copy /Y src\OneBind.luau dist\scripts\OneBind.luau >nul
