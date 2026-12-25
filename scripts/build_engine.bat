@echo off
:: Usage: build_engine.bat [debug|release] [project]   -> bin/engine.exe (see build.bat)
call "%~dp0build.bat" engine %*
