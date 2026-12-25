@echo off
:: Usage: build_editor.bat [debug|release] [project]   -> bin/editor.exe (see build.bat)
call "%~dp0build.bat" editor %*
