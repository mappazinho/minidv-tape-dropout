@echo off
rem Builds the plugin and MiniDVDropoutSetup.exe next to this file. Needs Visual Studio with C++.
cd /d "%~dp0"
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -prerelease -products * -property installationPath`) do set VS=%%i
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build mkdir build
if not exist MiniDVDropout.ofx.bundle\Contents\Win64 mkdir MiniDVDropout.ofx.bundle\Contents\Win64
cl /nologo /std:c++17 /O2 /W4 /EHsc /MT /LD MiniDVDropout.cpp /Fobuild\ /Fe:MiniDVDropout.ofx.bundle\Contents\Win64\MiniDVDropout.ofx /link /IMPLIB:build\MiniDVDropout.lib || exit /b 1
rc /nologo /fo build\setup.res setup.rc || exit /b 1
cl /nologo /std:c++17 /O2 /W4 /EHsc /MT /DUNICODE /D_UNICODE setup.cpp build\setup.res /Fobuild\ /Fe:MiniDVDropoutSetup.exe /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED "/MANIFESTDEPENDENCY:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='amd64' publicKeyToken='6595b64144ccf1df' language='*'" "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'" || exit /b 1
