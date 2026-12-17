@echo off
:: The game (bin/game.exe, build_game.bat). Extra arguments go to the executable.
cd /d "%~dp0bin"
game.exe %*
