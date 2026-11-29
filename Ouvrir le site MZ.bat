@echo off
setlocal
cd /d "%~dp0"
if not exist "userland\installer\server.py" (
  echo Le dossier MZ est incomplet : userland\installer\server.py est introuvable dans
  echo   %CD%
  echo Le ZIP n'a pas ete extrait en entier. Supprime ce dossier, extrais de nouveau le ZIP
  echo en entier ^(clic droit, Extraire tout^), attends la fin de l'extraction, puis relance ce fichier
  echo depuis le dossier extrait.
  pause
  exit /b 1
)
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
