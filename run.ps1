# Windows counterpart of run.sh: builds the remaster if needed and runs it
# against one of the checkout's installs: game_steam\ (a link to Steam's Civ3
# Complete, built in build\) or game_gog\ (a link to GOG's install, or its
# installer extracted by tools/extract-gog.sh, built in build-gog\). --steam
# or --gog picks one; without either, game_steam\ is used if it exists.
# Other arguments are passed to the game. Works from any PowerShell: it
# enters Visual Studio's developer environment itself when it isn't in one.
#
#   .\run.ps1 [--steam|--gog] [game arguments]
#
# The links can be junctions, which need no administrator rights:
#   New-Item -ItemType Junction game_gog -Target "C:\Program Files (x86)\GOG Galaxy\Games\Civilization III Complete"
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

$rest = @($args)
$release = $null
if ($rest.Count -gt 0 -and $rest[0] -in '--steam', '--gog') {
	$release = $rest[0].Substring(2)
	$rest = @($rest | Select-Object -Skip 1)
} elseif ((Test-Path game_steam) -or -not (Test-Path game_gog)) {
	$release = 'steam'
} else {
	$release = 'gog'
}
$game = Join-Path $PSScriptRoot "game_$release"
$build = if ($release -eq 'gog') { 'build-gog' } else { 'build' }
if (-not (Test-Path $game)) {
	Write-Error "run.ps1: $game not found (link the install there, see the top of this script)"
}

# The developer environment puts clang, CMake and Ninja on the path and sets
# VCPKG_ROOT, which the preset's toolchain file comes from.
if (-not $env:VCPKG_ROOT -or -not (Get-Command clang -ErrorAction SilentlyContinue)) {
	$installer = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer'
	$vs = & (Join-Path $installer 'vswhere.exe') -latest -prerelease -products * `
		-requires Microsoft.VisualStudio.Component.VC.Llvm.Clang -property installationPath
	if (-not $vs) { Write-Error 'run.ps1: no Visual Studio with its clang tools found' }
	# VsDevCmd runs vswhere itself and complains when it isn't on the path.
	$env:Path = "$installer;$env:Path"
	$arch = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'amd64' }
	Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
	Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments "-arch=$arch -host_arch=$arch" | Out-Null
}

if (-not (Test-Path tools\.venv\Scripts\python.exe)) {
	uv sync --project tools --frozen
	if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
# CMake writes the cache's paths with forward slashes.
$cached = "CIV3_DIR:PATH=$($game -replace '\\', '/')"
if (-not (Test-Path "$build\build.ninja") -or
	-not (Select-String -Path "$build\CMakeCache.txt" -SimpleMatch -Pattern $cached -Quiet)) {
	cmake --preset windows -B $build "-DCIV3_DIR=$game"
	if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
ninja -C $build
if ($LASTEXITCODE) { exit $LASTEXITCODE }
$env:CIV3_DIR = $game
& ".\$build\Civ3Remaster.exe" @rest
exit $LASTEXITCODE
