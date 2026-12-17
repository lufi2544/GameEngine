@echo off
:: The editor: opens the start scene (bin/editor.exe, build_editor.bat). Extra arguments go to the executable.
cd /d "%~dp0bin"
editor.exe %*
