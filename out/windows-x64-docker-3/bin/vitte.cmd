@echo off
powershell.exe -NoProfile -File "%~dp0vitte.ps1" %*
exit /b %ERRORLEVEL%
