@echo off

:: Generates source/generated/reflection_generated.h (type metadata of everything marked MY_STRUCT / MY_ENUM).
:: Called by build.bat and build_tests.bat after setup_cl (cl must be in PATH). Not meant to be run alone.
::   1. Builds the reflection tool into bin/, against the engine's own MayoranaFramework (one framework version).
::   2. Runs it over mayorana.h + every source/*.h. Marking a type is enough, there is no list to update.
:: Sets errorlevel 1 on failure, so the caller stops the build.

setlocal enabledelayedexpansion

set THIS_DIR=%~dp0
set SRC_DIR=%THIS_DIR%source
set BIN_DIR=%THIS_DIR%bin
set MAYORANA_DIR=%SRC_DIR%\MayoranaFramework\source
set TOOL_DIR=%SRC_DIR%\mayorana-reflection\source
set TOOL_EXE=%BIN_DIR%\mayorana-reflection.exe
set OUT_DIR=%SRC_DIR%\generated
set OUT_FILE=%OUT_DIR%\reflection_generated.h

if not exist "%BIN_DIR%" mkdir "%BIN_DIR%"
if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"

:: The tool is offline code (not the game) and still uses the CRT, which mayorana.h no longer brings: /FI includes it.
:: Own .obj / .pdb names so it never mixes with the engine ones.
cl /nologo /std:c++17 /Zi /EHsc /wd4996 /FIstdio.h /FIstdlib.h /FIstring.h /FIassert.h -I"%MAYORANA_DIR%" -I"%TOOL_DIR%" "%TOOL_DIR%\mayorana-reflection.cpp" -DMAYORANA /Fe:"%TOOL_EXE%" /Fo:"%BIN_DIR%\mayorana-reflection.obj" /Fd:"%BIN_DIR%\mayorana-reflection-vc.pdb" /link /SUBSYSTEM:CONSOLE > "%BIN_DIR%\mayorana-reflection-build.log"
if errorlevel 1 (
	type "%BIN_DIR%\mayorana-reflection-build.log"
	echo Reflection: building the tool FAILED
	exit /b 1
)

set HEADERS="%MAYORANA_DIR%\mayorana.h"
for %%f in ("%SRC_DIR%\*.h") do set HEADERS=!HEADERS! "%%f"

"%TOOL_EXE%" -o "%OUT_FILE%" %HEADERS%
if errorlevel 1 (
	echo Reflection: generation FAILED
	exit /b 1
)

echo Reflection: generated %OUT_FILE%
exit /b 0
