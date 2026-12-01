@echo off
setlocal
cd /d "%~dp0\.."
if "%MZ_INVITE_CODE%"=="" (
  echo Definis MZ_INVITE_CODE avec un code d'invitation avant de lancer le relais.
  exit /b 1
)
if "%MZ_MESSAGES_DB%"=="" set MZ_MESSAGES_DB=%CD%\messaging\messages.sqlite3
if "%MZ_MESSAGES_PORT%"=="" set MZ_MESSAGES_PORT=8765
python -m uvicorn messaging.server.app:app --host 127.0.0.1 --port %MZ_MESSAGES_PORT%
