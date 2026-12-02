@echo off
rem Ouvre le simulateur MZ-OS dans le navigateur : l'OS tel qu'il est sur la calculatrice,
rem sans rien installer. Les jeux et MZ Play (code ARM) ne s'y lancent pas.
cd /d "%~dp0"
if not exist "simulateur\MZ-Simulateur.html" (
  echo Le simulateur est introuvable : simulateur\MZ-Simulateur.html
  echo Le ZIP n'a pas ete extrait en entier.
  pause
  exit /b 1
)
start "" "%CD%\simulateur\MZ-Simulateur.html"
