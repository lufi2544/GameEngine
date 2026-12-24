@echo off
:: Usage: build_editor.bat [debug|release]   -> bin/editor.exe (see build.bat)
call "%~dp0build.bat" editor %*
