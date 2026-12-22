@echo off
setlocal
cd /d "%~dp0"
if not defined OUT set "OUT=D:\piARnoBuild"
if not exist "%OUT%" mkdir "%OUT%"
if not defined VCToolsInstallDir call "D:\visualstudio\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /MT test_index.cpp /Fo"%OUT%\test_index.obj" /Fe"%OUT%\test_index.exe"
if errorlevel 1 exit /b 1
if not "%~1"=="" (
  "%OUT%\test_index.exe" %*
  if errorlevel 1 exit /b 1
  exit /b 0
)
python replay_index.py "%OUT%"
exit /b %errorlevel%
