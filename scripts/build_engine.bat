@echo off
:: Usage: build_engine.bat [debug|release]   -> bin/engine.exe and bin/game.dll (see build.bat)
call "%~dp0build.bat" engine %*
