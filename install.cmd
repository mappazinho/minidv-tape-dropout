@echo off
rem Copies the plugin to the folder where Vegas Pro and other OFX editors look. Windows asks for permission first.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
xcopy /E /I /Y "%~dp0MiniDVDropout.ofx.bundle" "%CommonProgramW6432%\OFX\Plugins\MiniDVDropout.ofx.bundle" && echo Installed. Restart your video editor.
pause
