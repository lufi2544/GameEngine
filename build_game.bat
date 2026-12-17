@echo off
:: Usage: build_game.bat [debug|release]   -> bin/game.exe (see build.bat)
call "%~dp0build.bat" game %*
