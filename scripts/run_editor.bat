@echo off
setlocal

:: Usage: run_editor.bat [project] [options of the editor]
:: The editor (bin/editor.exe, build_editor.bat) with this project, its folder in projects\ (run_editor.bat projectphoenix). Without one it shows them all.
set FIRST=%~1
cd /d "%~dp0..\bin"
if "%FIRST%"=="" goto no_project
if "%FIRST:~0,2%"=="--" goto no_project
.\editor.exe --project %*
exit /b %errorlevel%

:no_project
.\editor.exe %*
exit /b %errorlevel%
