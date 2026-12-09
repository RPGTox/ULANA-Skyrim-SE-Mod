# The single entry point: builds, tests and packages ULANA for Skyrim SE.
#
#   powershell -ExecutionPolicy Bypass -File tools\build.ps1                build + unit tests (default)
#   tools\build.ps1 -Test                    build + unit tests + scenario test against the fake ULANA
#   tools\build.ps1 -Reconnect               + the reconnect test (fake ULANA killed and restarted)
#   tools\build.ps1 -Package                 build, test, Papyrus scripts, ULANA.esp, then dist\*.zip
#   tools\build.ps1 -Clean                   wipe build\ first
#
# Machine paths: each parameter, else its environment variable, else tools\build.local.ps1 (not in git; copy
# tools\build.local.example.ps1, which sets the same environment variables):
#   -Vcpkg      VCPKG_ROOT    vcpkg (always)
#   -SkyrimDir  SKYRIM_DIR    the game folder, for the Papyrus compiler (-Package)
#   -Spriggit   SPRIGGIT_CLI  Spriggit.CLI.exe, builds ULANA.esp (-Package)
#   -Ulana      ULANA_DIR     the ULANA repository: fake_game.exe and the protocol schemas (default: Documents\ULANA)
#   -Mingw      ULANA_MINGW   the fake ULANA's runtime DLLs, when they are not on PATH (optional)
param(
	[switch]$Clean,
	[switch]$Test,
	[switch]$Reconnect,
	[switch]$Package,
	[string]$Vcpkg,
	[string]$SkyrimDir,
	[string]$Spriggit,
	[string]$Ulana,
	[string]$Mingw
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
$local = Join-Path $PSScriptRoot "build.local.ps1"
if (Test-Path $local) { . $local }
if (-not $Vcpkg) { $Vcpkg = $env:VCPKG_ROOT }
if (-not $SkyrimDir) { $SkyrimDir = $env:SKYRIM_DIR }
if (-not $Spriggit) { $Spriggit = $env:SPRIGGIT_CLI }
if (-not $Ulana) { $Ulana = $env:ULANA_DIR }
if (-not $Ulana) { $Ulana = Join-Path ([Environment]::GetFolderPath('MyDocuments')) "ULANA" }
if (-not $Mingw) { $Mingw = $env:ULANA_MINGW }
$build = Join-Path $root "build"
$fakeGame = Join-Path $Ulana "build\bench\tools\fake_game.exe"
$schemas = Join-Path $Ulana "protocol\schemas"  # the source of truth (the bench build's copy can be stale)
if (-not $env:ULANA_SCHEMAS -and (Test-Path $schemas)) { $env:ULANA_SCHEMAS = $schemas }  # the unit tests' schemas

function Step($name) { Write-Output "==== $name" }
function Fail($what) { Write-Output "FAIL $what"; exit 1 }
function Need($value, $param, $envName) {
	if (-not $value) { Fail "set $param or $envName (or tools\build.local.ps1, see tools\build.local.example.ps1)" }
}

# ---- the plugin and the tests (MSVC in a VS developer shell) ----
function Build-Native {
	Step "plugin and tests"
	Need $Vcpkg "-Vcpkg" "VCPKG_ROOT"
	$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
	$pkgs = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages"
	$env:PATH = "$installer;$env:PATH"
	$env:VCPKG_ROOT = $Vcpkg
	$vs = & "$installer\vswhere.exe" -latest -products * -property installationPath
	Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
	Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
	$cmakeDir = (Get-ChildItem "$pkgs\Kitware.CMake_*\*\bin" -Directory -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
	$ninjaDir = (Get-ChildItem "$pkgs\Ninja-build.Ninja_*" -Directory -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
	if ($cmakeDir) { $env:PATH = "$cmakeDir;$env:PATH" }
	if ($ninjaDir) { $env:PATH = "$ninjaDir;$env:PATH" }
	Set-Location $root
	if ($Clean -and (Test-Path $build)) { Remove-Item -Recurse -Force $build }
	cmd /c "cmake --preset release 2>&1"
	if ($LASTEXITCODE) { Fail "cmake configure" }
	cmd /c "cmake --build --preset release 2>&1"
	if ($LASTEXITCODE) { Fail "build" }
}

function Test-Unit {
	Step "unit tests"
	& "$build\unit_tests.exe"
	if ($LASTEXITCODE) { Fail "unit tests" }
}

# With ULANA itself running, its WebSocket port is taken (the SDK has no port setting): the tests then use the
# file bridge in a folder of their own. Empty: the WebSocket transport.
function Get-TestBridge {
	if (-not (Get-Process -Name ULANA -ErrorAction SilentlyContinue)) { return "" }
	$dir = Join-Path $build "bridge"
	if (Test-Path $dir) { Remove-Item -Recurse -Force $dir }
	New-Item -ItemType Directory -Force $dir | Out-Null
	Write-Host "  ULANA is running: the tests use the file bridge ($dir)"
	return $dir
}

# Runs a mod program against the fake ULANA (which checks every message against the schemas).
function Invoke-WithFakeUlana([string]$mod, [string[]]$modArgs, [int]$seconds) {
	if (-not (Test-Path $fakeGame)) { Fail "fake ULANA not found: $fakeGame (build ULANA's bench preset, or pass -Ulana)" }
	if ($Mingw -and (Test-Path $Mingw)) { $env:PATH = "$Mingw;$env:PATH" }
	$log = Join-Path $build "fake_ulana.log"
	$fakeArgs = @('--as-ulana', '--quiet', '--seconds', "$seconds", '--schemas', $schemas)
	$bridge = Get-TestBridge
	if ($bridge) {
		$fakeArgs += @('--file', $bridge)
		$modArgs = @($modArgs) + @('--file', $bridge)
	}
	$fake = Start-Process -FilePath $fakeGame -ArgumentList $fakeArgs -PassThru -NoNewWindow -RedirectStandardOutput $log
	$null = $fake.Handle
	Start-Sleep -Milliseconds 800
	if ($modArgs.Count -gt 0) {
		$p = Start-Process -FilePath $mod -ArgumentList $modArgs -PassThru -NoNewWindow
	} else {
		$p = Start-Process -FilePath $mod -PassThru -NoNewWindow
	}
	$null = $p.Handle  # keeps its exit code readable
	$p.WaitForExit()
	if (-not $fake.WaitForExit(($seconds + 5) * 1000)) { Stop-Process -Id $fake.Id -Force }
	$lines = Get-Content $log
	# Write-Host: anything written to the output stream would become part of the return value.
	$lines | Where-Object { $_ -match '^FAIL|^summary' } | ForEach-Object { Write-Host "  fake ULANA: $_" }
	$fakeOk = [bool]($lines | Where-Object { $_ -eq 'PASS fake ULANA run' })
	return ($fakeOk -and $p.ExitCode -eq 0)
}

function Test-Scenario {
	Step "scenario test (fake ULANA, schema checks)"
	if (-not (Invoke-WithFakeUlana "$build\scenario_tests.exe" @() 75)) { Fail "scenario test" }
	Write-Output "PASS scenario test"
}

function Test-Reconnect {
	Step "reconnect test"
	$bridge = Get-TestBridge
	$testArgs = @('-Mod', "$build\scenario_tests.exe", '-FakeGame', $fakeGame, '-Schemas', $schemas)
	if ($bridge) { $testArgs += @('-Bridge', $bridge) }
	if ($Mingw) { $testArgs += @('-Mingw', $Mingw) }
	& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tests\reconnect\reconnect.ps1" @testArgs
	if ($LASTEXITCODE) { Fail "reconnect test" }
}

# ---- game data: Papyrus scripts, ULANA.esp ----
function Build-Papyrus {
	Step "Papyrus scripts"
	Need $SkyrimDir "-SkyrimDir" "SKYRIM_DIR"
	$compiler = Join-Path $SkyrimDir "Papyrus Compiler\PapyrusCompiler.exe"
	$data = Join-Path $SkyrimDir "Data"
	$flags = Join-Path $data "Source\Scripts\TESV_Papyrus_Flags.flg"
	$src = Join-Path $root "game_data\scripts"
	$out = Join-Path $build "papyrus"
	New-Item -ItemType Directory -Force $out | Out-Null
	$imports = @($src, (Join-Path $data "Source\Scripts"), (Join-Path $data "Scripts\Source")) -join ";"
	$failed = 0
	Get-ChildItem $src -Filter *.psc | ForEach-Object {
		& $compiler $_.FullName "-f=$flags" "-i=$imports" "-o=$out" -optimize | Select-Object -Last 2
		if ($LASTEXITCODE) { $failed++ }
	}
	if ($failed) { Fail "$failed Papyrus script(s)" }
}

function Build-Esp {
	Step "ULANA.esp"
	Need $Spriggit "-Spriggit" "SPRIGGIT_CLI"
	$out = Join-Path $build "plugin"
	New-Item -ItemType Directory -Force $out | Out-Null
	$esp = Join-Path $out "ULANA.esp"
	if (Test-Path $esp) { Remove-Item $esp }
	& $Spriggit deserialize -i (Join-Path $root "game_data\esp") -o $esp | Out-Null
	if (-not (Test-Path $esp)) { Fail "Spriggit could not build $esp" }
	Write-Output "built $esp ($((Get-Item $esp).Length) bytes)"
}

Build-Native
Test-Unit
if ($Test -or $Reconnect -or $Package) { Test-Scenario }
if ($Reconnect) { Test-Reconnect }
if ($Package) {
	Build-Papyrus
	Build-Esp
	Step "package"
	$version = (Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'project\(ULANA VERSION ([0-9.]+)').Matches[0].Groups[1].Value
	python (Join-Path $root "tools\package.py") $version
	if ($LASTEXITCODE) { Fail "package" }
}
Write-Output "PASS build"
exit 0
