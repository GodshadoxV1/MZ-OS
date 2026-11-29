@echo off
setlocal
cd /d "%~dp0"
if exist "..\.build\msys64\ucrt64\bin\arm-none-eabi-gcc.exe" set "PATH=%PATH%;%CD%\..\.build\msys64\ucrt64\bin"
set "PY=python"
where py >nul 2>nul && set "PY=py -3"
rem La detection USB de la calculatrice a besoin de libusb : le paquet pip libusb-package fournit la DLL.
%PY% -c "import libusb_package" >nul 2>nul
if errorlevel 1 (
  echo Installation de libusb pour detecter la calculatrice...
  %PY% -m pip install --user --quiet libusb-package
)
%PY% userland\installer\server.py --portal
if errorlevel 1 (
  echo Impossible de lancer le site MZ. Extrais le ZIP et verifie que Python 3 est installe.
  pause
)
