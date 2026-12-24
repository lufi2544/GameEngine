@echo off
setlocal

:: Usage: run_engine.bat [debug|release] [options of the engine]   (default: debug)
:: Builds the game and the engine without editor (bin/engine.exe + bin/game.dll, build_engine.bat) and runs it. If it does not build, it does not run.

set MODE=debug
set ARGUMENTS=%*
if /i "%~1"=="debug" goto mode_given
if /i "%~1"=="release" goto mode_given
goto build

:mode_given
set MODE=%~1
call set "ARGUMENTS=%%ARGUMENTS:*%~1=%%"

:build
call "%~dp0build_engine.bat" %MODE%
if errorlevel 1 (
	echo [run_engine] FAILED: it did not build ^(above^)
	exit /b 1
)
cd /d "%~dp0..\bin"
.\engine.exe %ARGUMENTS%
exit /b %errorlevel%
