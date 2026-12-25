
@echo off
setlocal

:: Usage: build_tests.bat [debug|release]   (default: debug)
:: Builds bin/engine_tests.exe from tests/engine_tests.cpp (its only translation unit), and the test games
:: (bin/test_game_*.dll, all from tests/game/test_game.cpp) that the tests load in place of game.dll.
:: Same compiler flags and libs as build.bat, so the tests compile the engine exactly like the game.
:: With the editor (WITH_EDITOR=1), so its logic can be tested too.

:: This folder, and the project's, above it. Before any shift: it moves %0 too, and dp0 would be another folder.
set SCRIPTS_DIR=%~dp0
for %%d in ("%~dp0..") do set THIS_DIR=%%~fd\
set SRC_DIR=%THIS_DIR%source
set TESTS_DIR=%THIS_DIR%tests
:: The game whose content and rules the tests read.
set PROJECT=projectphoenix
set BIN_DIR=%THIS_DIR%bin
set MAIN_FILE=%TESTS_DIR%/engine_tests.cpp
set MAYORANA_DIR=%SRC_DIR%/MayoranaFramework/source
set MAYORANA_REF=%SRC_DIR%/mayorana-reflection/source
set FLAGS=MAYORANA
set BINARY_NAME=engine_tests

set MODE=%1
if "%MODE%"=="" set MODE=debug

:: Keep in sync with build.bat.
set CFLAGS=/std:c++17 /Zi /FC /Oi /W4 /nologo
set CFLAGS=%CFLAGS% /wd4100 /wd4189 /wd4201 /wd4505 /wd4996
:: doctest uses C++ exceptions.
set CFLAGS=%CFLAGS% /EHsc /bigobj

if "%MODE%"=="release" (
	set CFLAGS=%CFLAGS% /O2 /DBUILD_RELEASE=1
) else (
	set CFLAGS=%CFLAGS% /Od /DBUILD_RELEASE=0
)

if not exist "%BIN_DIR%" mkdir "%BIN_DIR%"

cd /d "%BIN_DIR%"

call "%SCRIPTS_DIR%setup_cl_x64.bat"
if errorlevel 1 exit /b 1

:: The real game too: the tests that read data/ know its components (game_module_data.h). In a cmd of its own: build.bat sets its own
:: variables (CFLAGS...) and goes to its own folder. First: it generates the reflection, which the rest needs.
pushd "%SCRIPTS_DIR%"
cmd /c .\build.bat dll %MODE% %PROJECT%
set GAME_RESULT=%errorlevel%
popd
if not "%GAME_RESULT%"=="0" exit /b 1

echo Building the test games...
call :test_game a "/DTEST_GAME_CODE=1"
if errorlevel 1 exit /b 1
call :test_game b "/DTEST_GAME_CODE=2"
if errorlevel 1 exit /b 1
call :test_game move "/DTEST_GAME_MOVE"
if errorlevel 1 exit /b 1
call :test_game animate "/DTEST_GAME_ANIMATE"
if errorlevel 1 exit /b 1
call :test_game old "/DTEST_GAME_VERSION=1"
if errorlevel 1 exit /b 1
call :test_game other_structs "/DTEST_GAME_OTHER_STRUCTS"
if errorlevel 1 exit /b 1
call :test_game incomplete "/DTEST_GAME_INCOMPLETE"
if errorlevel 1 exit /b 1
call :test_game components "/DTEST_GAME_COMPONENTS=1"
if errorlevel 1 exit /b 1
call :test_game components_b "/DTEST_GAME_COMPONENTS=2"
if errorlevel 1 exit /b 1
call :test_game modes "/DTEST_GAME_MODES"
if errorlevel 1 exit /b 1
call :test_game overlay "/DTEST_GAME_OVERLAY"
if errorlevel 1 exit /b 1
call :test_game widgets "/DTEST_GAME_WIDGETS"
if errorlevel 1 exit /b 1
call :test_game travel "/DTEST_GAME_TRAVEL"
if errorlevel 1 exit /b 1
call :test_game mirror "/DTEST_GAME_MIRROR"
if errorlevel 1 exit /b 1

echo Building tests %MODE%...

cl /Fe:%BINARY_NAME% %CFLAGS% -I"%THIS_DIR%projects\%PROJECT%\source" -I"%SRC_DIR%" -I"%TESTS_DIR%" -I"%MAYORANA_DIR%" -I"%MAYORANA_REF%" "%MAIN_FILE%" -D%FLAGS% -DWITH_EDITOR=1 /link user32.lib gdi32.lib D3D11.lib d3dcompiler.lib winmm.lib /SUBSYSTEM:CONSOLE /nologo
exit /b %errorlevel%

:: :test_game <name> <its define> -> test_game_<name>.dll
:test_game
cl /LD /Fe:test_game_%1.dll /Fo:test_game_%1.obj /Fd:test_game_%1_vc.pdb %CFLAGS% /DWITH_CRT=1 %~2 -I"%SRC_DIR%" -I"%TESTS_DIR%" -I"%MAYORANA_DIR%" -I"%MAYORANA_REF%" "%TESTS_DIR%/game/test_game.cpp" -D%FLAGS% /link /DLL /nologo
exit /b %errorlevel%
