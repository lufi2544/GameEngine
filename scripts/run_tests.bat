@echo off
setlocal EnableDelayedExpansion

:: The project's folder, above this one.
set SCRIPTS_DIR=%~dp0
for %%d in ("%~dp0..") do set THIS_DIR=%%~fd\
:: The game whose content the tests read.
set PROJECT=projectphoenix

:: Usage: run_tests.bat [category|suite ...] [doctest options]
::
::   run_tests.bat                 quick check: every suite except the slow tests, plus boot
::   run_tests.bat data            one category (or several: run_tests.bat data threading)
::   run_tests.bat serializer      one suite (any name that is not a category is taken as a suite)
::   run_tests.bat boot            only launches bin/engine.exe and bin/editor.exe: each has to render 30 frames, save a
::                                 screenshot and exit with 0
::   run_tests.bat slow            only the slow tests (name ending in "(slow)")
::   run_tests.bat all             everything: every suite, the slow tests and boot (not performance)
::   run_tests.bat performance     only the performance tests: the real game in scenarios against its budgets (release build;
::                                 never in the quick check nor in all). One: run_tests.bat performance -tc="perf: meshes"
::   run_tests.bat editor          the editor: also the scripts that use the real one, and a start with each kind of tab. Only here:
::                                 never in the quick check nor in all (run it when the editor is touched)
::   run_tests.bat data -s         options starting with - go to doctest as they are
::
:: Runs from bin/ (engine_tests goes to the saved\ of its project by itself, like the game: ../data is its content). Returns 0 only if everything passed.
::
:: Categories: one line per category, the suites it runs (TEST_SUITE_BEGIN names). A new suite goes in one of them.
set CATEGORY_core=smoke,log,memory,subsystem,perf,math,light,string_table,platform,window,input,paths,project,project_selector,events,input_manager,actions,player_controller,player_start,gameplay_tags,camera_component,camera,debug_draw,picking,image_writer,image_reader,command_line,ui,assets,asset_file,addon,animation,widgets,perf_budget,config,game_assets,blueprint
set CATEGORY_threading=trace,mailbox,actors,game_module,game_module_data,game_mode,component_manager
set CATEGORY_data=text,reflection,serializer,level_file,level_change
:: editor: the editor logic, with simulated mouse, keys and pick answers (engine_tests is built with the editor); and editor_live, the real
:: editor following scripts (--script). That one only when asked: left out of the quick check and of all.
set CATEGORY_editor=editor,editor_browser,asset_references,editor_menu,editor_tab,editor_text_import,editor_script,editor_live,telemetry,animation_tool,widget_tool,data_asset_inspector,blueprint_editor
:: game: the game's rules (projects\projectphoenix\source\game\battle\...), compiled into engine_tests as they are.
set CATEGORY_game=battle,dialog,quest,block24
:: functional: launches the real game (bin/engine.exe + game.dll, build.bat) with levels and checks exit code and --dump.
set CATEGORY_functional=functional
set BOOT_IN_functional=1
:: render: levels rendered with WARP and compared with golden images (tests/data/render/), plus boot.
set CATEGORY_render=render
set BOOT_IN_render=1
:: performance: the performance tests (context/perf_budgets.md). Only when asked: left out of the quick check and of all.
set CATEGORY_performance=performance
:: cook: what is marked and the pack (cook, in all too), and the game cook.bat makes (cook_live, only when asked).
set CATEGORY_cook=cook,cook_live

set SUITES=
set DOCTEST_OPTIONS=
set B_ANY_SELECTION=0
set B_ALL=0
set B_SLOW_ONLY=0
set B_BOOT=0
set B_RUN_DOCTEST=0
set B_PERF=0
set B_EDITOR=0
set B_COOK=0

:parse_args
if "%~1"=="" goto args_done
set ARG=%~1
if "!ARG:~0,1!"=="-" (
	:: cmd splits arguments at '=' too: "-tc=name" arrives as "-tc" "name". Glue doctest's options that take a value.
	set B_VALUE_OPTION=0
	for %%o in (-tc -tce -ts -tse -sc -sce -ob -rs -f -aa -c -dt-) do if /i "!ARG!"=="%%o" set B_VALUE_OPTION=1
	if "!B_VALUE_OPTION!"=="1" (
		set DOCTEST_OPTIONS=!DOCTEST_OPTIONS! "!ARG!=%~2"
		shift
	) else (
		set DOCTEST_OPTIONS=!DOCTEST_OPTIONS! %1
	)
) else if /i "!ARG!"=="all" (
	set B_ANY_SELECTION=1
	set B_ALL=1
) else if /i "!ARG!"=="slow" (
	set B_ANY_SELECTION=1
	set B_SLOW_ONLY=1
) else if /i "!ARG!"=="boot" (
	set B_ANY_SELECTION=1
	set B_BOOT=1
) else if defined CATEGORY_!ARG! (
	if /i "!ARG!"=="performance" set B_PERF=1
	if /i "!ARG!"=="editor" set B_EDITOR=1
	if /i "!ARG!"=="cook" set B_COOK=1
	set B_ANY_SELECTION=1
	set B_RUN_DOCTEST=1
	set SUITES=!SUITES!,!CATEGORY_%ARG%!
	if defined BOOT_IN_!ARG! set B_BOOT=1
) else (
	set B_ANY_SELECTION=1
	set B_RUN_DOCTEST=1
	set SUITES=!SUITES!,!ARG!
)
shift
goto parse_args
:args_done

:: No selection: the quick check.
if "%B_ANY_SELECTION%"=="0" (
	set B_RUN_DOCTEST=1
	set B_BOOT=1
)

:: The game as it is given: cooked, and copied to another folder.
set COOK_TEST_DIR=%THIS_DIR%cooked\windows_test
if "%B_COOK%"=="1" (
	if exist "%COOK_TEST_DIR%" rmdir /s /q "%COOK_TEST_DIR%"
	call "%SCRIPTS_DIR%cook.bat" %PROJECT%
	if errorlevel 1 (
		echo [run_tests] FAILED
		exit /b 1
	)
	mkdir "%COOK_TEST_DIR%"
	for %%f in ("%THIS_DIR%cooked\windows\*.zip") do "%SystemRoot%\System32\tar.exe" -x -f "%%f" -C "%COOK_TEST_DIR%"
	if errorlevel 1 exit /b 1
)

cd /d "%THIS_DIR%bin"
set TESTS_RESULT=0

:: The performance tests, and the ones that use the real editor, only when asked for.
set LEFT_OUT=
if "%B_PERF%"=="0" set LEFT_OUT=!LEFT_OUT!,performance
if "%B_EDITOR%"=="0" set LEFT_OUT=!LEFT_OUT!,editor_live
if "%B_COOK%"=="0" set LEFT_OUT=!LEFT_OUT!,cook_live
set LEFT_OUT_FILTER=
if defined LEFT_OUT set LEFT_OUT_FILTER="-tse=!LEFT_OUT:~1!"

if "%B_ALL%"=="1" (
	.\engine_tests.exe !LEFT_OUT_FILTER! %DOCTEST_OPTIONS%
	if errorlevel 1 set TESTS_RESULT=1
	set B_BOOT=1
) else (
	if "%B_RUN_DOCTEST%"=="1" (
		set SUITE_FILTER=
		if defined SUITES set SUITE_FILTER=-ts=!SUITES:~1!
		.\engine_tests.exe !SUITE_FILTER! !LEFT_OUT_FILTER! "-tce=*(slow)" %DOCTEST_OPTIONS%
		if errorlevel 1 set TESTS_RESULT=1
	)
	if "%B_SLOW_ONLY%"=="1" (
		.\engine_tests.exe "-tc=*(slow)" !LEFT_OUT_FILTER! %DOCTEST_OPTIONS%
		if errorlevel 1 set TESTS_RESULT=1
	)
)

if "%B_BOOT%"=="1" (
	call :boot
	if errorlevel 1 set TESTS_RESULT=1
)
if "%B_EDITOR%"=="1" (
	call :boot_tabs
	if errorlevel 1 set TESTS_RESULT=1
)

cd /d "%THIS_DIR%"
if "%B_COOK%"=="1" (
	:: Playing it wrote nothing next to it.
	if exist "%COOK_TEST_DIR%\logs" (
		echo [cook] FAILED: it wrote in its own folder
		set TESTS_RESULT=1
	)
	dir /s /b "%COOK_TEST_DIR%" | findstr /i /c:"\logs" /c:"\screenshots" /c:"\loaded" > NUL && set TESTS_RESULT=1
	rmdir /s /q "%COOK_TEST_DIR%"
)
if "%TESTS_RESULT%"=="0" (
	echo [run_tests] OK
) else (
	echo [run_tests] FAILED
)
exit /b %TESTS_RESULT%

:: Minimized and without focus: it does not get in the way, and starting minimized is itself checked (it used to crash).
:: Launches the game like a player would and checks it renders and quits cleanly. A crash gives a non zero exit code;
:: a hang is killed after 30 seconds.
:boot
call :boot_one engine
if errorlevel 1 exit /b 1
call :boot_one editor
if errorlevel 1 exit /b 1
:: The performance overlay (F3) open, in both builds: it draws with the engine's UI.
call :boot_one engine --perf on
if errorlevel 1 exit /b 1
call :boot_one editor --perf on
if errorlevel 1 exit /b 1
:: The telemetry tool, in a window of its own.
call :boot_one editor --tool telemetry
if errorlevel 1 exit /b 1
:: The list of the projects: what it is without one.
call :boot_one editor --tool projects
if errorlevel 1 exit /b 1
exit /b 0

:: The editor with an asset of each kind of tab.
:boot_tabs
call :boot_one editor --asset ../data/actors/hero_kira.asset
if errorlevel 1 exit /b 1
call :boot_one editor --asset ../data/animations/kira.asset
if errorlevel 1 exit /b 1
call :boot_one editor --asset ../data/widgets/battle_hud.asset
if errorlevel 1 exit /b 1
call :boot_one editor --asset ../data/dialogs/intro.asset
call :boot_one editor --asset ../data/examples/blueprints/example_terminal.asset
if errorlevel 1 exit /b 1
call :boot_one editor --asset ../data/meshes/drone.asset
if errorlevel 1 exit /b 1
call :boot_one editor --asset ../data/textures/crab.asset
if errorlevel 1 exit /b 1
exit /b 0

:: :boot_one <game|editor> [option value]: bin/<name>.exe with the start level.
:boot_one
set BOOT_EXE=%1.exe
set BOOT_ARGS='--project','%PROJECT%',
if not "%~2"=="" set BOOT_ARGS=%BOOT_ARGS%'%~2','%~3',
if "%~2"=="--tool" set BOOT_ARGS='%~2','%~3',
set BOOT_SHOT=%THIS_DIR%bin\run_tests_boot_%1.png
if exist "%BOOT_SHOT%" del "%BOOT_SHOT%"
powershell -NoProfile -Command "$p = Start-Process -FilePath '.\%BOOT_EXE%' -ArgumentList %BOOT_ARGS%'--window','minimized','--log','run_tests_boot.log','--screenshot','\"%BOOT_SHOT%\"','--frames','30' -PassThru -WindowStyle Minimized; if(-not $p.WaitForExit(30000)) { $p.Kill(); exit 2 }; exit $p.ExitCode"
set BOOT_RESULT=%ERRORLEVEL%
if not "%BOOT_RESULT%"=="0" (
	echo [boot] FAILED: %BOOT_EXE% exit code %BOOT_RESULT% ^(2 = did not quit in 30 s^)
	exit /b 1
)
if not exist "%BOOT_SHOT%" (
	echo [boot] FAILED: %BOOT_EXE% quit without writing the screenshot
	exit /b 1
)
del "%BOOT_SHOT%"
echo [boot] OK: %BOOT_EXE% %~2 %~3 rendered 30 frames, saved a screenshot and quit
exit /b 0
