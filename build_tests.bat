
@echo off

:: Usage: build_tests.bat [debug|release]   (default: debug)
:: Builds bin/engine_tests.exe from tests/engine_tests.cpp (its only translation unit).
:: Same compiler flags and libs as build.bat, so the tests compile the engine exactly like the game.
:: With the editor (WITH_EDITOR=1), so its logic can be tested too.

set THIS_DIR=%~dp0
set SRC_DIR=%THIS_DIR%/source
set TESTS_DIR=%THIS_DIR%/tests
set BIN_DIR=bin
set MAIN_FILE=%TESTS_DIR%/engine_tests.cpp
set MAYORANA_DIR=%SRC_DIR%/MayoranaFramework/source
set MAYORANA_REF=%SRC_DIR%/mayorana-reflection/source
set FLAGS=MAYORANA
set BINARY_NAME=engine_tests
set BUILD_DIR=%THIS_DIR%/build

set MODE=%1
if "%MODE%"=="" set MODE=debug

:: Keep in sync with build.bat.
set CFLAGS=/std:c++17 /Zi /FC /Oi /W4 /nologo
set CFLAGS=%CFLAGS% /wd4100 /wd4189 /wd4201 /wd4505 /wd4996
:: doctest uses C++ exceptions.
set CFLAGS=%CFLAGS% /EHsc

if "%MODE%"=="release" (
	set CFLAGS=%CFLAGS% /O2 /DBUILD_RELEASE=1
) else (
	set CFLAGS=%CFLAGS% /Od /DBUILD_RELEASE=0
)

if not exist %BIN_DIR% mkdir %BIN_DIR%

cd %BIN_DIR%

call %BUILD_DIR%/setup_cl_x64.bat

call "%THIS_DIR%generate_reflection.bat"
if errorlevel 1 exit /b 1

echo Building tests %MODE%...

cl /Fe:%BINARY_NAME% %CFLAGS% -I%SRC_DIR% -I%TESTS_DIR% -I%MAYORANA_DIR% -I%MAYORANA_REF% %MAIN_FILE% -D%FLAGS% -DWITH_EDITOR=1 /link user32.lib gdi32.lib D3D11.lib d3dcompiler.lib winmm.lib /SUBSYSTEM:CONSOLE /nologo
