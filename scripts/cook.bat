@echo off
setlocal

:: Usage: cook.bat
::
:: The game that is given to people: cooked\windows\<name>\ (its .exe, game.dll and game.pack) and its .zip. The Windows twin of cook.sh
:: (each platform cooks its own).
::   1. builds it (build.bat cooked) and the editor, which does the cook;
::   2. cooks what is marked in Settings > Cook into game.pack (editor --cook);
::   3. puts the folder together and compresses it.
:: The name of the game is the line of data\game_name.txt. If something fails, what there was in cooked\ stays as it was.

:: This folder, and the project's, above it: everything here is from that one.
set SCRIPTS_DIR=%~dp0
for %%d in ("%~dp0..") do set THIS_DIR=%%~fd\
cd /d "%THIS_DIR%"
set OUT_DIR=cooked\windows
set WORK_DIR=cooked\windows_work

set NAME=
set /p NAME=<data\game_name.txt
if "%NAME%"=="" (
	echo [cook] FAILED: data\game_name.txt has to have the name of the game
	exit /b 1
)

call "%SCRIPTS_DIR%build.bat" editor
if errorlevel 1 goto failed
cd /d "%THIS_DIR%"
call "%SCRIPTS_DIR%build.bat" cooked
if errorlevel 1 goto failed
cd /d "%THIS_DIR%"

if exist "%WORK_DIR%" rmdir /s /q "%WORK_DIR%"
mkdir "%WORK_DIR%\%NAME%"
if errorlevel 1 goto failed

echo Cooking...
bin\editor.exe --cook "%THIS_DIR%%WORK_DIR%\%NAME%\game.pack" --log "%THIS_DIR%logs\cook.log"
if errorlevel 1 goto failed

copy /y bin\cooked\engine.exe "%WORK_DIR%\%NAME%\%NAME%.exe" > NUL
if errorlevel 1 goto failed
copy /y bin\cooked\game.dll "%WORK_DIR%\%NAME%\game.dll" > NUL
if errorlevel 1 goto failed

:: The tar of Windows 10 and later makes .zip files too.
"%SystemRoot%\System32\tar.exe" -a -c -f "%WORK_DIR%\%NAME%.zip" -C "%WORK_DIR%" "%NAME%"
if errorlevel 1 goto failed

:: All good: in place of the last one.
if exist "%OUT_DIR%" rmdir /s /q "%OUT_DIR%"
move "%WORK_DIR%" "%OUT_DIR%" > NUL
if errorlevel 1 goto failed
echo [cook] OK: %OUT_DIR%\%NAME% and %NAME%.zip
exit /b 0

:failed
echo [cook] FAILED (above, and logs\cook.log)
if exist "%WORK_DIR%" rmdir /s /q "%WORK_DIR%"
exit /b 1
