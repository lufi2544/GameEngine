
@echo off

:: Usage: build.bat [debug|release]   (default: debug)

:: Set variables
set THIS_DIR=%~dp0
set SRC_DIR=%THIS_DIR%/source
set TESTS_DIR=%~dp0/tests
set BIN_DIR=bin
set MAIN_FILE=%SRC_DIR%/win32_main.cpp
set MAYORANA_DIR=%SRC_DIR%/MayoranaFramework/source
set MAYORANA_REF=%SRC_DIR%/mayorana-reflection/source
set FLAGS=MAYORANA
set BINARY_NAME=engine
set BUILD_DIR=%THIS_DIR%/build

set MODE=%1
if "%MODE%"=="" set MODE=debug

:: Common flags: C++17, debug info always (also in release, to debug crashes), warning level 4.
:: /FC full paths in errors (clickable in 4coder), /Oi intrinsics.
set CFLAGS=/std:c++17 /Zi /FC /Oi /W4 /nologo

:: Warnings disabled on purpose:
::   4100 unreferenced parameter            (callbacks and platform stubs)
::   4189 local initialized but not used    (debug locals)
::   4201 nameless struct/union             (math types)
::   4505 unreferenced static function      (unity build: everything is static)
::   4996 CRT function "unsafe" (fopen...)  (the CRT is being removed anyway)
set CFLAGS=%CFLAGS% /wd4100 /wd4189 /wd4201 /wd4505 /wd4996

if "%MODE%"=="release" (
	set CFLAGS=%CFLAGS% /O2
) else (
	set CFLAGS=%CFLAGS% /Od
)

if not exist %BIN_DIR% mkdir %BIN_DIR%

cd %BIN_DIR%

:: Set up MSVC environment (ensure it's the correct script)
call %BUILD_DIR%/setup_cl_x64.bat

:: Type metadata for the reflection system, rebuilt every time so it never gets out of sync with the code.
call "%THIS_DIR%generate_reflection.bat"
if errorlevel 1 exit /b 1

echo Building %MODE%...

:: Compile with MSVC
:: Using Fe: in stead of OUT, since we are using unity build.
cl /Fe:%BINARY_NAME% %CFLAGS% -I%SRC_DIR% -I%TESTS_DIR% -I%MAYORANA_DIR% -I%MAYORANA_REF% %MAIN_FILE% -D%FLAGS% /link user32.lib D3D11.lib d3dcompiler.lib winmm.lib /SUBSYSTEM:CONSOLE /nologo

:: print the generated code to a file( we can do this more elegantly with the game files, but is fine ).
::%BINARY_NAME% > game_generated.h
