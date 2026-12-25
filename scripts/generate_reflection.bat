@echo off

:: Generates the type metadata of everything marked MY_STRUCT / MY_ENUM, twice (the macOS twin: generate_reflection.sh):
::   - source/generated/reflection_generated.h: the engine's (mayorana.h + every source/*.h);
::   - source/game/generated/game_reflection_generated.h: the game's (mayorana.h + math_lib.h + name.h + asset_types.h + actor_types.h + every source/game/*.h and
::     source/game/*/*.h), which game.dll compiles and hands to the engine (GameModuleData, game_api.h).
:: Each pass also writes its header of types (-t): engine_types_generated.h (the engine's components, MY_STRUCT(Component=Mesh)) and
:: game_types_generated.h (the game's, MY_STRUCT(Component=Health) / MY_STRUCT(DataAsset=Dialog)): their enum and names for the macros.
:: And its header of sizes (-s): engine_sizes_generated.h from data\engine_sizes.config, game_sizes_generated.h from data\game_sizes.config
:: (the arrays marked MY_PROPERTY(ConfigSize)).
:: Called by build.bat and build_tests.bat after setup_cl (cl must be in PATH). Not meant to be run alone.
::   1. Builds the reflection tool into bin/, against the engine's own MayoranaFramework (one framework version).
::   2. Runs it over each list of headers. Marking a type is enough, there is no list to update.
:: Sets errorlevel 1 on failure, so the caller stops the build.

setlocal enabledelayedexpansion

:: The project's folder, above this one.
for %%d in ("%~dp0..") do set THIS_DIR=%%~fd\
set SRC_DIR=%THIS_DIR%source
set BIN_DIR=%THIS_DIR%bin
set MAYORANA_DIR=%SRC_DIR%\MayoranaFramework\source
set TOOL_DIR=%SRC_DIR%\mayorana-reflection\source
set TOOL_EXE=%BIN_DIR%\mayorana-reflection.exe
set OUT_DIR=%SRC_DIR%\generated
set OUT_FILE=%OUT_DIR%\reflection_generated.h
set TYPES_FILE=%OUT_DIR%\engine_types_generated.h
set SIZES_FILE=%OUT_DIR%\engine_sizes_generated.h
set CALLBACKS_FILE=%OUT_DIR%\engine_callbacks_generated.cpp
set API_FILE=%OUT_DIR%\engine_api_functions_generated.h
set API_NAMES_FILE=%OUT_DIR%\engine_api_names_generated.h
set SUBSYSTEM_TYPES_FILE=%OUT_DIR%\subsystem_types_generated.h
set SUBSYSTEM_TABLE_FILE=%OUT_DIR%\subsystem_table_generated.cpp
set DATA_DIR=%THIS_DIR%data
set GAME_DIR=%SRC_DIR%\game
set GAME_OUT_DIR=%GAME_DIR%\generated
set GAME_OUT_FILE=%GAME_OUT_DIR%\game_reflection_generated.h
set GAME_TYPES_FILE=%GAME_OUT_DIR%\game_types_generated.h
set GAME_SIZES_FILE=%GAME_OUT_DIR%\game_sizes_generated.h
set GAME_CALLBACKS_FILE=%GAME_OUT_DIR%\game_callbacks_generated.cpp

if not exist "%BIN_DIR%" mkdir "%BIN_DIR%"
if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"
if not exist "%GAME_OUT_DIR%" mkdir "%GAME_OUT_DIR%"

:: The tool is offline code (not the game) and still uses the CRT, which mayorana.h no longer brings: /FI includes it.
:: Own .obj / .pdb names so it never mixes with the engine ones.
cl /nologo /std:c++17 /Zi /EHsc /wd4996 /FIstdio.h /FIstdlib.h /FIstring.h /FIassert.h -I"%MAYORANA_DIR%" -I"%TOOL_DIR%" "%TOOL_DIR%\mayorana-reflection.cpp" -DMAYORANA /Fe:"%TOOL_EXE%" /Fo:"%BIN_DIR%\mayorana-reflection.obj" /Fd:"%BIN_DIR%\mayorana-reflection-vc.pdb" /link /SUBSYSTEM:CONSOLE > "%BIN_DIR%\mayorana-reflection-build.log"
if errorlevel 1 (
	type "%BIN_DIR%\mayorana-reflection-build.log"
	echo Reflection: building the tool FAILED
	exit /b 1
)

set HEADERS="%MAYORANA_DIR%\mayorana.h"
rem By their names, from source\: with whole paths, the list goes over the 8191 characters of a cmd line if the folder is a long one.
pushd "%SRC_DIR%"
for %%f in (*.h) do set HEADERS=!HEADERS! "%%f"

rem -t: the components its structs declare (MY_STRUCT(Component=Mesh)), their enum and names in their own header.
rem -s: the sizes of its MY_PROPERTY(ConfigSize) arrays (data\engine_sizes.config), a #define each.
rem -c: the callbacks its components ask for. -a: the functions the game may call (MY_GAME_API()). -u: the subsystems (MY_ENUM(Subsystems)).
"%TOOL_EXE%" -o "%OUT_FILE%" -t "%TYPES_FILE%" engine -s "%DATA_DIR%\engine_sizes.config" "%SIZES_FILE%" -c "%CALLBACKS_FILE%" -a "%API_FILE%" "%API_NAMES_FILE%" -u "%SUBSYSTEM_TYPES_FILE%" "%SUBSYSTEM_TABLE_FILE%" %HEADERS%
set REFLECTION_RESULT=%errorlevel%
popd
if not "%REFLECTION_RESULT%"=="0" (
	echo Reflection: generation FAILED
	exit /b 1
)

echo Reflection: generated %OUT_FILE%

:: The game's: the engine types it may use in its structs (vec3_t... with math_lib.h, name_t with name.h, soft_asset_t with asset_types.h, actor_handle_t with actor_types.h), under the game's own numbers.
set GAME_HEADERS="%MAYORANA_DIR%\mayorana.h" "%SRC_DIR%\math_lib.h" "%SRC_DIR%\name.h" "%SRC_DIR%\asset_types.h" "%SRC_DIR%\actor_types.h"
for %%f in ("%GAME_DIR%\*.h") do set GAME_HEADERS=!GAME_HEADERS! "%%f"
for /d %%d in ("%GAME_DIR%\*") do (
	if /i not "%%~nxd"=="generated" (
		for %%f in ("%%d\*.h") do set GAME_HEADERS=!GAME_HEADERS! "%%f"
	)
)

rem -t: its types (MY_STRUCT(Component=Health), MY_STRUCT(DataAsset=Dialog)), their enum and names in their own header.
rem -s: the sizes of its MY_PROPERTY(ConfigSize) arrays (data\game_sizes.config), a #define each.
rem -c: the callbacks its components and its game modes ask for.
"%TOOL_EXE%" -o "%GAME_OUT_FILE%" -t "%GAME_TYPES_FILE%" game -s "%DATA_DIR%\game_sizes.config" "%GAME_SIZES_FILE%" -c "%GAME_CALLBACKS_FILE%" %GAME_HEADERS%
if errorlevel 1 (
	echo Reflection: generation of the game's FAILED
	exit /b 1
)

echo Reflection: generated %GAME_OUT_FILE%
exit /b 0
