@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>nul
if errorlevel 1 (
  python scripts\serve.py --open-browser
) else (
  py -3 scripts\serve.py --open-browser
)
if errorlevel 1 (
  echo Impossible de lancer le site MZ. Extrais le ZIP et verifie que Python 3 est installe.
  pause
)
