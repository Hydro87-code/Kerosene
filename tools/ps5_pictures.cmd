@echo off
setlocal EnableExtensions
rem The PS5 build's pictures, from your own PC copy of the game (tools\ps5_pictures.cpp).
rem   tools\ps5_pictures.cmd "<game>\data\ttdb\ui\ttdb_ui.ttpf" "<Kerosene folder>"
if "%~2"=="" (echo ps5_pictures.cmd "<game>\data\ttdb\ui\ttdb_ui.ttpf" "<Kerosene folder>" & exit /b 2)
for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%I\VC\Auxiliary\Build\vcvars64.bat" >nul
set "O=%TEMP%\kerosene_ps5_pictures"
if not exist "%O%" mkdir "%O%"
cl /nologo /std:c++17 /O2 /EHsc /MT /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS "%~dp0ps5_pictures.cpp" "%~dp0..\src\ttpf.cpp" /Fo"%O%\\" /Fe"%O%\ps5_pictures.exe" /link user32.lib ole32.lib >"%O%\build.txt" || (type "%O%\build.txt" & exit /b 1)
"%O%\ps5_pictures.exe" %1 %2
