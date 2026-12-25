@echo off
setlocal
cd /d "%~dp0"
if not defined OUT set "OUT=D:\piARnoBuild"
if not defined VCToolsInstallDir call D:\visualstudio\VC\Auxiliary\Build\vcvars64.bat
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /utf-8 /std:c++17 /MT multiview.cpp /Fo"%OUT%\center.obj" /Fe"%OUT%\center.exe"
if errorlevel 1 exit /b 1
exit /b 0
