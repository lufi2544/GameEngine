@echo off
:: The game in the engine without editor (bin/engine.exe + bin/game.dll, build_engine.bat). Extra arguments go to the executable.
cd /d "%~dp0bin"
engine.exe %*
