@echo off
setlocal

:: Usage: build.bat [all|editor|engine|dll|cooked] [debug|release] [project]   (defaults: all, debug, projectphoenix; any order)
::   project: a folder of projects\, the game whose code is built. The editor and the engine are the same for all of them.
::   editor -> bin/editor.exe (WITH_EDITOR=1): opens the level in the editor, Play to run the game.
::   engine -> bin/engine.exe (WITH_EDITOR=0): runs the game, nothing of the editor compiled in.
::   dll    -> bin/<library>.dll only: the project's code (projects/<project>/source/game/), which both executables load. Its name, the
::             library of its .project.
::   cooked -> bin/cooked/: engine to give to people: release, without a console and with its icon inside. The same code: that it is the
::             cooked game it sees by itself, by its game.pack (ContentIsCooked). cook.bat calls it and packs it.
::   all    -> everything but cooked (what the tests need, and what to build before a commit).
:: editor and engine build the project's code too: without it they do not open it.
:: build_editor.bat / build_engine.bat call this one: the flags live only here.

:: Set variables
:: This folder, and the project's, above it. Before any shift: it moves %0 too, and dp0 would be another folder.
set SCRIPTS_DIR=%~dp0
for %%d in ("%~dp0..") do set THIS_DIR=%%~fd\
set SRC_DIR=%THIS_DIR%source
set TESTS_DIR=%THIS_DIR%tests
set BIN_DIR=%THIS_DIR%bin
set MAIN_FILE=%SRC_DIR%/win32_main.cpp
set MAYORANA_DIR=%SRC_DIR%/MayoranaFramework/source
set MAYORANA_REF=%SRC_DIR%/mayorana-reflection/source
set FLAGS=MAYORANA

set TARGET=all
set MODE=debug
set PROJECT=projectphoenix
:parse_arguments
if "%~1"=="" goto arguments_done
if /i "%~1"=="all" (
	set TARGET=all
) else if /i "%~1"=="editor" (
	set TARGET=editor
) else if /i "%~1"=="engine" (
	set TARGET=engine
) else if /i "%~1"=="dll" (
	set TARGET=dll
) else if /i "%~1"=="cooked" (
	set TARGET=cooked
) else if /i "%~1"=="debug" (
	set MODE=debug
) else if /i "%~1"=="release" (
	set MODE=release
) else if exist "%THIS_DIR%projects\%~1\*.project" (
	set PROJECT=%~1
) else (
	echo build.bat: unknown argument "%~1". Usage: build.bat [all^|editor^|engine^|dll^|cooked] [debug^|release] [a folder of projects\]
	exit /b 1
)
shift
goto parse_arguments
:arguments_done

:: What its code is called: between the quotes of the line of its .project.
set PROJECT_DIR=%THIS_DIR%projects\%PROJECT%
set LIBRARY=
for %%f in ("%PROJECT_DIR%\*.project") do for /f "usebackq tokens=1,2" %%a in ("%%~ff") do if "%%a"=="library" set LIBRARY=%%~b
if "%LIBRARY%"=="" (
	echo build.bat: projects\%PROJECT% has no .project that says its library
	exit /b 1
)

set SUBSYSTEM_FLAGS=/SUBSYSTEM:CONSOLE
set ICON_FILE=
:: The icon of the cooked game: cook.bat says which one. By itself, the engine's.
if "%COOK_ICON%"=="" set COOK_ICON=%THIS_DIR%data\engine\engine.ico
if "%TARGET%"=="cooked" (
	set MODE=release
	set BIN_DIR=%THIS_DIR%bin\cooked
	REM Without a console; it starts where the others do (win32_crt.cpp).
	set SUBSYSTEM_FLAGS=/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup
	set ICON_FILE=icon.res
)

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
	REM Release does not link the C library (source/win32_crt.cpp has what the compiler needs from it):
	REM   /IGNORE:4210 global constructors: win32_crt.cpp runs them.
	REM   /GS- no check of local buffers, /Gs + /STACK the whole stack ready from the start instead of growing page by page.
	set CFLAGS=%CFLAGS% /O2 /DWITH_CRT=0 /DBUILD_RELEASE=1 /GS- /Gs1048576
	set LINK_FLAGS=/NODEFAULTLIB kernel32.lib /STACK:1048576,1048576 /IGNORE:4210
	REM The DLL has no entry point either: it has nothing to do when it is loaded.
	set DLL_LINK_FLAGS=/NODEFAULTLIB kernel32.lib /NOENTRY
) else (
	set CFLAGS=%CFLAGS% /Od /DWITH_CRT=1 /DBUILD_RELEASE=0
	set LINK_FLAGS=
	set DLL_LINK_FLAGS=
)

if not exist "%BIN_DIR%" mkdir "%BIN_DIR%"

cd /d "%BIN_DIR%"

:: Set up MSVC environment
call "%SCRIPTS_DIR%setup_cl_x64.bat"
if errorlevel 1 exit /b 1

:: Type metadata for the reflection system, rebuilt every time so it never gets out of sync with the code. The engine's
:: and the game's: game.dll needs its own too (its components, GameModuleData).
call "%SCRIPTS_DIR%generate_reflection.bat" %PROJECT%
if errorlevel 1 exit /b 1

:: The game's code first: the executables do not start without it.
call :compile_dll
if errorlevel 1 exit /b 1
if "%TARGET%"=="dll" exit /b 0

if "%TARGET%"=="cooked" (
	echo 1 ICON "%COOK_ICON:\=/%"> icon.rc
	rc /nologo /fo icon.res icon.rc
	if errorlevel 1 exit /b 1
	call :compile engine 0
	if errorlevel 1 exit /b 1
	exit /b 0
)

if not "%TARGET%"=="engine" (
	call :compile editor 1
	if errorlevel 1 exit /b 1
)
if not "%TARGET%"=="editor" (
	call :compile engine 0
	if errorlevel 1 exit /b 1
)
exit /b 0

:: :compile_dll -> <library>.dll, from its own translation unit (the project's source/game/game_main.cpp). Its own .obj and .pdb too.
:: Hot reload (game_module.h): an engine running loads a copy of it, so the linker can write this one.
::   - <library>.dll.lock exists while it is written: the engine does not take a DLL the linker has not finished;
::   - the linker's .pdb has a new name every build: a debugger keeps the old one open, and the DLL names its own.
:compile_dll
echo Building %LIBRARY%.dll, the code of %PROJECT% (%MODE%)...
echo building > %LIBRARY%.dll.lock
del %LIBRARY%_link_*.pdb > NUL 2> NUL
cl /LD /Fe:%LIBRARY%.dll /Fo:%LIBRARY%_dll.obj /Fd:%LIBRARY%_dll_vc.pdb %CFLAGS% -I"%PROJECT_DIR%\source" -I"%SRC_DIR%" -I"%MAYORANA_DIR%" -I"%MAYORANA_REF%" "%PROJECT_DIR%/source/game/game_main.cpp" -D%FLAGS% /link /DLL /PDB:%LIBRARY%_link_%random%.pdb %DLL_LINK_FLAGS% /nologo
set DLL_RESULT=%errorlevel%
del %LIBRARY%.dll.lock
exit /b %DLL_RESULT%

:: :compile <executable name> <WITH_EDITOR 0|1>
:: Each executable has its own .obj and compiler .pdb (/Fo, /Fd) so the two builds never overwrite each other's.
:compile
echo Building %1 (%MODE%)...
cl /Fe:%1 /Fo:%1.obj /Fd:%1_vc.pdb %CFLAGS% -I"%SRC_DIR%" -I"%TESTS_DIR%" -I"%MAYORANA_DIR%" -I"%MAYORANA_REF%" "%MAIN_FILE%" -D%FLAGS% -DWITH_EDITOR=%2 /link user32.lib gdi32.lib D3D11.lib d3dcompiler.lib winmm.lib %ICON_FILE% %SUBSYSTEM_FLAGS% %LINK_FLAGS% /nologo
exit /b %errorlevel%
