@echo off
title Settlers III races for The Settlers IV
cd /d "%~dp0"
if not exist runtime\python.exe (
  echo Please extract the whole zip file first, and then start Install.cmd in the extracted folder.
  pause
  exit /b 1
)
runtime\python.exe tools\install.py %*
set RESULT=%ERRORLEVEL%
echo.
pause
exit /b %RESULT%
