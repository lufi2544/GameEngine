# Everything a Windows PC needs to build and run the engine (setup.bat, in the project's folder, calls it). Each step only does
# what is missing, so it can be run again.
#   1. Git: only if it is needed to bring the submodules;
#   2. the submodules (source/MayoranaFramework, source/mayorana-reflection), by https: no SSH key nor GitHub account;
#   3. the C++ compiler and the Windows SDK: the Build Tools of Visual Studio 2022, if no Visual Studio here has them;
#   4. builds everything, which is also the check that it works.
# D3D11, its shader compiler and the rest the engine uses come with Windows 10 and 11.
# What it downloads is from Git for Windows and Microsoft, and it is not run without their valid signature.

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue' # with its bar, Invoke-WebRequest is many times slower
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

$Root = Split-Path -Parent $PSScriptRoot
$Repository = 'https://github.com/lufi2544/GameEngine.git'
$Downloads = Join-Path $env:TEMP 'engine_setup'

function Write-Step($Text) { Write-Host "`n[setup] $Text" -ForegroundColor Cyan }

# Downloads a program, checks who signed it and runs it as administrator (Windows asks). Fails if it does not end well.
function Install-Program($Name, $Url, $Signer, $Arguments)
{
	New-Item -ItemType Directory -Force $Downloads | Out-Null
	$File = Join-Path $Downloads "$Name.exe"
	Write-Host "Downloading $Url"
	Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $File
	$Signature = Get-AuthenticodeSignature $File
	if(($Signature.Status -ne 'Valid') -or ($Signature.SignerCertificate.Subject -notlike "*$Signer*"))
	{
		throw "$Name is not signed by $Signer ($($Signature.Status)): not run"
	}
	Write-Host "Installing $Name (Windows will ask for permission)..."
	$Process = Start-Process -FilePath $File -ArgumentList $Arguments -Verb RunAs -Wait -PassThru
	Remove-Item $File -Force -ErrorAction SilentlyContinue
	if($Process.ExitCode -eq 3010) # installed: Windows wants to restart at some point
	{
		$script:RestartNeeded = $true
	}
	elseif($Process.ExitCode -ne 0)
	{
		throw "installing $Name failed (exit code $($Process.ExitCode))"
	}
}

# git.exe, also if it was installed after this console was opened. Null if there is none.
function Find-Git
{
	$Command = Get-Command git.exe -ErrorAction SilentlyContinue
	if($Command) { return $Command.Source }
	foreach($Folder in @($env:ProgramFiles, ${env:ProgramFiles(x86)}, (Join-Path $env:LOCALAPPDATA 'Programs')))
	{
		$Path = Join-Path $Folder 'Git\cmd\git.exe'
		if(Test-Path $Path) { return $Path }
	}
	return $null
}

# Git, on the project. Its submodules are written with SSH addresses: here they go by https. Its text goes to the console as it is.
function Invoke-Git
{
	& $script:Git -C $Root -c 'url.https://github.com/.insteadOf=git@github.com:' @args | Out-Host
	if($LASTEXITCODE -ne 0) { throw "git $args failed" }
}

function Test-Submodules
{
	return (Test-Path (Join-Path $Root 'source\MayoranaFramework\source\mayorana.h')) -and
	       (Test-Path (Join-Path $Root 'source\mayorana-reflection\source\mayorana-reflection.cpp'))
}

# The compiler and the SDK, as the build finds them.
function Test-Compiler
{
	& cmd.exe /d /c "call `"$PSScriptRoot\setup_cl_x64.bat`" > NUL 2>&1 && where /q rc" | Out-Null
	return $LASTEXITCODE -eq 0
}

try
{
	$RestartNeeded = $false
	if(([Environment]::OSVersion.Version.Major -lt 10) -or -not [Environment]::Is64BitOperatingSystem)
	{
		throw 'the engine needs Windows 10 or 11, 64 bits'
	}

	Write-Step 'Submodules'
	$HasRepository = Test-Path (Join-Path $Root '.git')
	if($HasRepository -or -not (Test-Submodules))
	{
		$Git = Find-Git
		if(-not $Git)
		{
			$Release = Invoke-RestMethod -UseBasicParsing 'https://api.github.com/repos/git-for-windows/git/releases/latest'
			$Asset = $Release.assets | Where-Object { $_.name -match '^Git-[\d.]+-64-bit\.exe$' } | Select-Object -First 1
			if(-not $Asset) { throw 'the installer of Git was not found' }
			Install-Program 'Git' $Asset.browser_download_url 'Johannes Schindelin' '/VERYSILENT /NORESTART /SP-'
			$Git = Find-Git
			if(-not $Git) { throw 'Git was installed but it is not found: open another console and run setup.bat again' }
		}
		if(-not $HasRepository)
		{
			# Downloaded as a .zip: made a repository, which knows the version of each submodule. The files stay as they are.
			Invoke-Git init --quiet
			Invoke-Git remote add origin $Repository
		}
		& $Git -C $Root rev-parse --quiet --verify HEAD | Out-Null
		if($LASTEXITCODE -ne 0)
		{
			Invoke-Git fetch --quiet origin main
			Invoke-Git reset --quiet --mixed FETCH_HEAD
		}
		if(-not (Test-Submodules))
		{
			Invoke-Git submodule update --init --recursive
		}
	}
	if(-not (Test-Submodules)) { throw 'the submodules are not in source\' }
	Write-Host 'OK'

	Write-Step 'C++ compiler and Windows SDK'
	if(-not (Test-Compiler))
	{
		Write-Host 'Not in this PC: the Build Tools of Visual Studio 2022. Several GB, it can take a while.'
		Install-Program 'vs_BuildTools' 'https://aka.ms/vs/17/release/vs_BuildTools.exe' 'Microsoft Corporation' `
			('--passive --wait --norestart --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 ' +
			 '--add Microsoft.VisualStudio.Component.Windows11SDK.26100')
		if(-not (Test-Compiler)) { throw 'the Build Tools were installed but the compiler is not found: restart the PC and run setup.bat again' }
	}
	Write-Host 'OK'

	Write-Step 'Building everything'
	& cmd.exe /d /c "call `"$PSScriptRoot\build.bat`" all debug" | Out-Host
	if($LASTEXITCODE -ne 0) { throw 'it did not build (above)' }

	Write-Host "`n[setup] OK. The game: scripts\run_engine.bat   The editor: scripts\run_editor.bat" -ForegroundColor Green
	if($RestartNeeded) { Write-Host '[setup] Windows asks for a restart when you can.' }
	exit 0
}
catch
{
	Write-Host "`n[setup] FAILED: $($_.Exception.Message)" -ForegroundColor Red
	exit 1
}
