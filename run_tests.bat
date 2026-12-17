@echo off
setlocal EnableDelayedExpansion

:: Usage: run_tests.bat [category|suite ...] [doctest options]
::
::   run_tests.bat                 quick check: every suite except the slow tests, plus boot
::   run_tests.bat data            one category (or several: run_tests.bat data threading)
::   run_tests.bat serializer      one suite (any name that is not a category is taken as a suite)
::   run_tests.bat boot            only launches the game: it has to render 30 frames, save a screenshot and exit with 0
::   run_tests.bat slow            only the slow tests (name ending in "(slow)")
::   run_tests.bat all             everything: every suite, the slow tests and boot
::   run_tests.bat data -s         options starting with - go to doctest as they are
::
:: Runs from bin/ like the game, so ../data paths resolve the same way. Returns 0 only if everything passed.
::
:: Categories: one line per category, the suites it runs (TEST_SUITE_BEGIN names). A new suite goes in one of them.
set CATEGORY_core=smoke,memory,math,string_table,platform,window,camera,image_writer,command_line
set CATEGORY_threading=mailbox
set CATEGORY_data=text,reflection,serializer,scene_file
:: functional: launches the real game (bin/engine.exe, build.bat) with scenes and checks exit code and --dump.
set CATEGORY_functional=functional
set BOOT_IN_functional=1
:: render: scenes rendered with WARP and compared with golden images (tests/data/render/), plus boot.
set CATEGORY_render=render
set BOOT_IN_render=1

set SUITES=
set DOCTEST_OPTIONS=
set B_ANY_SELECTION=0
set B_ALL=0
set B_SLOW_ONLY=0
set B_BOOT=0
set B_RUN_DOCTEST=0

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

cd /d %~dp0bin
set TESTS_RESULT=0

if "%B_ALL%"=="1" (
	.\engine_tests.exe %DOCTEST_OPTIONS%
	if errorlevel 1 set TESTS_RESULT=1
	set B_BOOT=1
) else (
	if "%B_RUN_DOCTEST%"=="1" (
		set SUITE_FILTER=
		if defined SUITES set SUITE_FILTER=-ts=!SUITES:~1!
		.\engine_tests.exe !SUITE_FILTER! "-tce=*(slow)" %DOCTEST_OPTIONS%
		if errorlevel 1 set TESTS_RESULT=1
	)
	if "%B_SLOW_ONLY%"=="1" (
		.\engine_tests.exe "-tc=*(slow)" %DOCTEST_OPTIONS%
		if errorlevel 1 set TESTS_RESULT=1
	)
)

if "%B_BOOT%"=="1" (
	call :boot
	if errorlevel 1 set TESTS_RESULT=1
)

cd /d %~dp0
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
set BOOT_SHOT=%~dp0bin\run_tests_boot.png
if exist "%BOOT_SHOT%" del "%BOOT_SHOT%"
powershell -NoProfile -Command "$p = Start-Process -FilePath '.\engine.exe' -ArgumentList '--screenshot','\"%BOOT_SHOT%\"','--frames','30' -PassThru -WindowStyle Minimized; if(-not $p.WaitForExit(30000)) { $p.Kill(); exit 2 }; exit $p.ExitCode"
set BOOT_RESULT=%ERRORLEVEL%
if not "%BOOT_RESULT%"=="0" (
	echo [boot] FAILED: engine.exe exit code %BOOT_RESULT% ^(2 = did not quit in 30 s^)
	exit /b 1
)
if not exist "%BOOT_SHOT%" (
	echo [boot] FAILED: engine.exe quit without writing the screenshot
	exit /b 1
)
del "%BOOT_SHOT%"
echo [boot] OK: the game rendered 30 frames, saved a screenshot and quit
exit /b 0
