@echo off
setlocal
cd /d "%~dp0"
if exist "..\.build\msys64\ucrt64\bin\arm-none-eabi-gcc.exe" set "PATH=%PATH%;%CD%\..\.build\msys64\ucrt64\bin"
where py >nul 2>nul
if errorlevel 1 (
  python userland\installer\server.py --portal
) else (
  py -3 userland\installer\server.py --portal
)
if errorlevel 1 (
  echo Impossible de lancer le site MZ. Extrais le ZIP et verifie que Python 3 est installe.
  pause
)
