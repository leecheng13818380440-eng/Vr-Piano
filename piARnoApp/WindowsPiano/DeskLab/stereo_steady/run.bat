@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "PYTHONUTF8=1"
set "RUNTIME=%LOCALAPPDATA%\StereoDeskPiano"
set "APP_PY=%RUNTIME%\.venv\Scripts\python.exe"
if defined VIRTUAL_ENV set "APP_PY=%VIRTUAL_ENV%\Scripts\python.exe"
if not defined HAND_MODEL set "HAND_MODEL=%RUNTIME%\hand_landmarker.task"
if not exist "%APP_PY%" (
  echo Python environment missing. See README.md or activate your virtual environment.
  goto failed
)
if /i "%~1"=="--report" (
  "%APP_PY%" -B -X utf8 "%~dp0piano.py" --report
  pause
  exit /b
)
if /i "%~1"=="--selftest" (
  "%APP_PY%" -B -X utf8 "%~dp0piano.py" %*
  exit /b
)
if not exist "%HAND_MODEL%" (
  echo Hand model missing. Set HAND_MODEL to your hand_landmarker.task file. See README.md.
  goto failed
)
echo Stereo desk piano - steady v3.5 (1 hand)
"%APP_PY%" -B -X utf8 "%~dp0piano.py" %* 2>>"%~dp0run.log"
if not errorlevel 1 exit /b 0
echo Startup failed. Check run.log in this folder.
:failed
pause
exit /b 1
