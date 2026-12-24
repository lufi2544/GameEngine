@echo off

:: The MSVC x64 compiler in the PATH, for the script that calls this one. Sets errorlevel 1 if this PC does not have it (setup.bat installs it).
:: vswhere (it comes with every Visual Studio installer) says where it is: any version, edition or drive, the Build Tools too.

if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" (
	where /q cl && exit /b 0
)

:: vcvarsall uses vswhere too.
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
set "VC_PATH="
for /f "usebackq delims=" %%i in (`vswhere.exe -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>NUL`) do set "VC_PATH=%%i"
if not defined VC_PATH goto no_compiler
call "%VC_PATH%\VC\Auxiliary\Build\vcvarsall.bat" amd64 > NUL
where /q cl || goto no_compiler
exit /b 0

:no_compiler
echo The C++ compiler of Visual Studio is not in this PC: run setup.bat, in the project's folder, once.
exit /b 1
