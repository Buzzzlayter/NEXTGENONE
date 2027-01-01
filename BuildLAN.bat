@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Scripts\LAN\Build.ps1" %*
exit /b %errorlevel%
