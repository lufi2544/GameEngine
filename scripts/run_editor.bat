@echo off
:: The editor: opens the start level (bin/editor.exe, build_editor.bat). Extra arguments go to the executable.
cd /d "%~dp0..\bin"
.\editor.exe %*
