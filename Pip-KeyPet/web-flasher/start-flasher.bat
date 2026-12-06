@echo off
setlocal
title Pipa Web Flasher (localhost:8765)
echo Starting Pipa Web Flasher...
python "%~dp0serve.py" %*
if errorlevel 1 (
  echo.
  echo Failed to start Python server. Make sure Python 3 is installed and added to PATH.
  pause
)
