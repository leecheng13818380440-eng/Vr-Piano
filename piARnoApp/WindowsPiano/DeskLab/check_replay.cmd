@echo off
setlocal
cd /d "%~dp0"
if "%OUT%"=="" set "OUT=D:\piARnoBuild"
if "%~1"=="" exit /b 2
set "FIXTURES=%~f1"
if not defined VCToolsInstallDir call "D:\visualstudio\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
cl /nologo /EHsc /std:c++17 /utf-8 /MT test_pair_replay.cpp /Fo"%OUT%\pair_review.obj" /Fe"%OUT%\pair_review.exe"
if errorlevel 1 exit /b 1
python compare_replay.py "%FIXTURES%" "%OUT%\pair_review.exe"
exit /b %errorlevel%
