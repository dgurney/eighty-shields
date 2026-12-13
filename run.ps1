# Windows counterpart of run.sh: builds the remaster if needed (cargo's
# release build, in target\release\) and runs it against the checkout's
# game_gog\ (a link to GOG's install, or its installer extracted by
# tools/extract-gog.sh). The arguments are passed to the game.
#
#   .\run.ps1 [game arguments]
#
# The link can be a junction, which needs no administrator rights:
#   New-Item -ItemType Junction game_gog -Target "C:\Program Files (x86)\GOG Galaxy\Games\Civilization III Complete"
#
# SDL3 is built from source (sdl3-sys), which takes CMake: where none is on
# the path, this script enters Visual Studio's developer environment, which
# has the CMake of its C++ CMake tools.
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

$game = Join-Path $PSScriptRoot 'game_gog'
if (-not (Test-Path $game)) {
	Write-Error "run.ps1: $game not found (link the install there, see the top of this script)"
}

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
	$installer = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer'
	$vs = & (Join-Path $installer 'vswhere.exe') -latest -prerelease -products * `
		-requires Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath
	if (-not $vs) { Write-Error 'run.ps1: no CMake on the path, and no Visual Studio with its C++ CMake tools' }
	# VsDevCmd runs vswhere itself and complains when it isn't on the path.
	$env:Path = "$installer;$env:Path"
	$arch = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'amd64' }
	Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
	Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments "-arch=$arch -host_arch=$arch" | Out-Null
}

cargo build --release --locked -p civ3-main -p civ3-mcp-proxy
if ($LASTEXITCODE) { exit $LASTEXITCODE }
$env:CIV3_DIR = $game
& '.\target\release\EightyShields.exe' @args
exit $LASTEXITCODE
