@echo off
setlocal

:: Usage: run_engine.bat <project> [debug|release] [options of the engine]   (default: debug). The project: its folder in projects\ (projectphoenix)
:: Builds the game and the engine without editor (bin/engine.exe, build_engine.bat) and runs it. If it does not build, it does not run.

set PROJECT=%~1
if "%PROJECT%"=="" goto no_project
if not exist "%~dp0..\projects\%PROJECT%\*.project" goto no_project
set MODE=debug
set ARGUMENTS=%*
call set "ARGUMENTS=%%ARGUMENTS:*%PROJECT%=%%"
if /i "%~2"=="debug" goto mode_given
if /i "%~2"=="release" goto mode_given
goto build

:mode_given
set MODE=%~2
call set "ARGUMENTS=%%ARGUMENTS:*%~2=%%"

:build
call "%~dp0build_engine.bat" %MODE% %PROJECT%
if errorlevel 1 (
	echo [run_engine] FAILED: it did not build ^(above^)
	exit /b 1
)
cd /d "%~dp0..\bin"
.\engine.exe --project %PROJECT% %ARGUMENTS%
exit /b %errorlevel%

:no_project
echo [run_engine] FAILED: which project? run_engine.bat ^<its folder in projects^>
exit /b 1
