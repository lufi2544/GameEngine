@echo off

:: Usage: setup.bat   (a double click is enough; again, it only does what is missing)
:: Leaves a Windows PC with nothing installed ready to build and run the engine: scripts\setup.ps1 says how.
:: After it: scripts\run_engine.bat.

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\setup.ps1"
set SETUP_RESULT=%errorlevel%
pause
exit /b %SETUP_RESULT%
