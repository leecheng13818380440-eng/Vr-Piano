@echo off
setlocal
cd /d "%~dp0"
if not defined OUT set "OUT=D:\piARnoBuild"
if not defined VCToolsInstallDir call "D:\visualstudio\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /std:c++17 /utf-8 /MT shadow_replay.cpp /Fo"%OUT%\shadow.obj" /Fe"%OUT%\shadow.exe"
if errorlevel 1 exit /b 1
"%OUT%\shadow.exe" "%OUT%\DeskHands\tapnet-v1.txt" %*
exit /b %errorlevel%
