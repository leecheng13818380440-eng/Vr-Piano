@echo off
setlocal
cd /d "%~dp0.."
if "%OUT%"=="" set "OUT=D:\piARnoBuild"
if not defined VCToolsInstallDir call "D:\visualstudio\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
if not "%1"=="--built" (
 call WindowsPiano\build.cmd
 if errorlevel 1 exit /b 1
)
for %%t in (PerformanceScoreTest MoonPracticeTest) do (
 cl /nologo /EHsc /std:c++17 /utf-8 /I 1stParty\OVR\Include MidiTests\%%t.cpp /Fo"%OUT%\%%t.obj" /Fe"%OUT%\%%t.exe"
 if errorlevel 1 exit /b 1
)
"%OUT%\PerformanceScoreTest.exe" "%OUT%\assets\chopin.leap" "%OUT%\assets\moon81.bin"
if errorlevel 1 exit /b 1
"%OUT%\MoonPracticeTest.exe" "%OUT%\assets\moon81.bin"
if errorlevel 1 exit /b 1
start "" /wait "%OUT%\PianoStudioVR.exe" --test
if errorlevel 1 exit /b 1
findstr /B PASS "%OUT%\NativeTest.log"
