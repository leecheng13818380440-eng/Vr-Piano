@echo off
setlocal
cd /d "%~dp0"
if not defined OUT set "OUT=D:\piARnoBuild"
if not defined VCToolsInstallDir call D:\visualstudio\VC\Auxiliary\Build\vcvars64.bat
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /utf-8 /std:c++17 /MT multiview.cpp /Fo"%OUT%\multi.obj" /Fe"%OUT%\multi.exe"
if errorlevel 1 exit /b 1
python -c "import lab;[print(k,n,int(k in lab.HELD)) for k,(_,n,_) in lab.works.items()]" > "%OUT%\manifest-v2.txt"
if errorlevel 1 exit /b 1
cd /d "%OUT%\assets"
"%OUT%\multi.exe" "%OUT%\DeskHands\tapnet-v1.txt" "%OUT%\LabData\tapnet-v2.txt" < "%OUT%\manifest-v2.txt" > "%OUT%\LabData\v2-run.txt"
if errorlevel 1 exit /b 1
findstr /b "metric validation N duration" "%OUT%\LabData\v2-run.txt"
