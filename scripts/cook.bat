@echo off
setlocal

:: Usage: cook.bat <project>   (its folder in projects\: cook.bat projectphoenix)
::
:: The game that is given to people: cooked\windows\<name>\ (its .exe, game.dll and game.pack) and its .zip. The Windows twin of cook.sh
:: (each platform cooks its own).
::   1. builds the editor, and cooks what is marked in Settings > Cook into game.pack (editor --cook);
::   2. builds the game (build.bat cooked), with its icon inside;
::   3. puts the folder together and compresses it.
:: Its name and its icon are the ones of Settings > Cook, or the project's and the engine's: the cook leaves them next to the pack. If something fails, what there was in cooked\ stays as it was.

:: This folder, and the project's, above it: everything here is from that one.
set SCRIPTS_DIR=%~dp0
for %%d in ("%~dp0..") do set THIS_DIR=%%~fd\
cd /d "%THIS_DIR%"
set OUT_DIR=cooked\windows
set WORK_DIR=cooked\windows_work

set PROJECT=%~1
if "%PROJECT%"=="" goto no_project
if not exist "projects\%PROJECT%\*.project" goto no_project

:: Between the quotes of a line of its .project: its code.
set LIBRARY=
for %%f in ("projects\%PROJECT%\*.project") do for /f "usebackq tokens=1,*" %%a in ("%%~ff") do (
	if "%%a"=="library" set LIBRARY=%%~b
)

:: --no-editor-build: with the one there is. The editor asks for it so (Actions > Cook the game): it is that one, running,
:: and Windows does not write over it.
if "%~2"=="--no-editor-build" goto editor_built
call "%SCRIPTS_DIR%build.bat" editor %PROJECT%
if errorlevel 1 goto failed
:editor_built
cd /d "%THIS_DIR%"

if exist "%WORK_DIR%" rmdir /s /q "%WORK_DIR%"
mkdir "%WORK_DIR%"
if errorlevel 1 goto failed

echo Cooking...
bin\editor.exe --project %PROJECT% --cook "%THIS_DIR%%WORK_DIR%\game.pack" --log "%THIS_DIR%projects\%PROJECT%\saved\logs\cook.log"
if errorlevel 1 goto failed

:: What it is called (UTF-8), and the game with its icon inside.
chcp 65001 > NUL
set NAME=
set /p NAME=<"%WORK_DIR%\game.name"
if "%NAME%"=="" goto failed
set COOK_ICON=%THIS_DIR%%WORK_DIR%\game.ico
call "%SCRIPTS_DIR%build.bat" cooked %PROJECT%
if errorlevel 1 goto failed
cd /d "%THIS_DIR%"
mkdir "%WORK_DIR%\%NAME%"
if errorlevel 1 goto failed
move "%WORK_DIR%\game.pack" "%WORK_DIR%\%NAME%\game.pack" > NUL
if errorlevel 1 goto failed

copy /y bin\cooked\engine.exe "%WORK_DIR%\%NAME%\%NAME%.exe" > NUL
if errorlevel 1 goto failed
copy /y "bin\cooked\%LIBRARY%.dll" "%WORK_DIR%\%NAME%\game.dll" > NUL
if errorlevel 1 goto failed

:: The tar of Windows 10 and later makes .zip files too.
"%SystemRoot%\System32\tar.exe" -a -c -f "%WORK_DIR%\%NAME%.zip" -C "%WORK_DIR%" "%NAME%"
if errorlevel 1 goto failed

:: They were only to make it.
del "%WORK_DIR%\game.name" "%WORK_DIR%\game.ico"

:: All good: in place of the last one.
if exist "%OUT_DIR%" rmdir /s /q "%OUT_DIR%"
move "%WORK_DIR%" "%OUT_DIR%" > NUL
if errorlevel 1 goto failed
echo [cook] OK: %OUT_DIR%\%NAME% and %NAME%.zip
exit /b 0

:failed
echo [cook] FAILED (above, and saved\logs\cook.log of the project)
if exist "%WORK_DIR%" rmdir /s /q "%WORK_DIR%"
exit /b 1

:no_project
echo [cook] FAILED: which project? cook.bat ^<its folder in projects^>
exit /b 1
