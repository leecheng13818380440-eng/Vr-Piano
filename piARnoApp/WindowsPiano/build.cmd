@echo off
setlocal
cd /d "%~dp0.."
if "%OUT%"=="" set "OUT=D:\piARnoBuild"
if not exist "%OUT%" mkdir "%OUT%"
if not defined VCToolsInstallDir call "D:\visualstudio\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
copy /b DesktopPiano\core.js+DesktopPiano\keyboard.js+WindowsPiano\detect.js "%OUT%\PianoDetector.cjs" /Y >nul
if errorlevel 1 exit /b 1
for %%f in (grand.pcm *.lesson *.mid chopin.leap chopin.skin *NOTICE* OFL-Music.txt) do copy /Y XrSamples\XrPassthrough\assets\%%f "%OUT%\assets\" >nul
cl /MP /nologo /O2 /EHsc /std:c++17 /utf-8 /MT /I XrSamples\XrPassthrough\Src /I 1stParty\OVR\Include WindowsPiano\main.cpp XrSamples\XrPassthrough\Src\midi\*.cpp /Fo"%OUT%\\" /Fe"%OUT%\PianoStudioVR.exe" /link ole32.lib user32.lib gdi32.lib winmm.lib opengl32.lib comctl32.lib /subsystem:windows
