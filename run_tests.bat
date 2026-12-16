
@echo off

:: Usage: run_tests.bat [doctest options]   e.g. run_tests.bat -tc="mailbox*"   or   run_tests.bat -s
:: Runs from bin/ like the game, so ../data paths resolve the same way. Returns doctest's exit code.

cd /d %~dp0bin
.\engine_tests.exe %*
set TESTS_RESULT=%ERRORLEVEL%
cd /d %~dp0
exit /b %TESTS_RESULT%
