@echo off
setlocal
cd /d "%~dp0"
if exist "..\.build\msys64\ucrt64\bin\arm-none-eabi-gcc.exe" set "PATH=%PATH%;%CD%\..\.build\msys64\ucrt64\bin"
where python >nul 2>nul || goto :prerequis
where arm-none-eabi-gcc >nul 2>nul || goto :prerequis
where dfu-util >nul 2>nul || goto :prerequis
python userland\installer\server.py
if errorlevel 1 pause
exit /b
:prerequis
echo Installe les outils Windows indiques dans README.md puis relance ce fichier.
pause
exit /b 1
