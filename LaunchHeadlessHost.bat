@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Scripts\LAN\Start.ps1" -Headless %*
exit /b %errorlevel%
