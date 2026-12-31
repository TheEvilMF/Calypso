# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# First-time setup (Calypso's "Set up" runs this): the game, updated to 1.06, translated and built from the player's
# own disc. Re-running it repairs or continues: every step checks what is already there.
#   setup.ps1 [-SkipBuild] [-SkipEvilHd]
# Needs: the extracted disc in game\disc\PS3_GAME; Python 3, Rust (cargo), LLVM (clang-cl), CMake and the Visual Studio
# Build Tools (C++) -- listed with their install commands when one is missing. Downloads the official updates from
# Sony (about 158 MB). Takes about 1.5-2 hours, most of it compiling.
param([switch]$SkipBuild, [switch]$SkipEvilHd)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$t0 = Get-Date
function Say([string]$s) { "{0,5:n0}s  {1}" -f ((Get-Date) - $t0).TotalSeconds, $s }
function Fail([string]$s) { Say "SETUP STOPPED: $s"; exit 1 }

Say 'Calypso setup: Twisted Metal (BCUS98106), version 1.06'

# 1. tools
$missing = @()
$py = Get-Command py -ErrorAction SilentlyContinue
if (-not $py) { $py = Get-Command python -ErrorAction SilentlyContinue }
if (-not $py) { $missing += 'Python 3.11+ (winget install Python.Python.3.12)' }
if (-not (Get-Command cargo -ErrorAction SilentlyContinue) -and -not (Test-Path "$env:USERPROFILE\.cargo\bin\cargo.exe")) { $missing += 'Rust (winget install Rustlang.Rustup)' }
if (-not (Test-Path 'C:\Program Files\LLVM\bin\clang-cl.exe')) { $missing += 'LLVM / clang-cl (winget install LLVM.LLVM)' }
if (-not (Get-Command cmake -ErrorAction SilentlyContinue) -and -not (Test-Path 'C:\Program Files\CMake\bin\cmake.exe')) { $missing += 'CMake (winget install Kitware.CMake)' }
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = if (Test-Path $vswhere) { & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath } else { $null }
if (-not $vs) { $missing += 'Visual Studio Build Tools with C++ (winget install Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --passive")' }
if ($missing) { Fail ("these are needed first:`n      " + ($missing -join "`n      ")) }
Say 'tools: Python, Rust, LLVM, CMake, Visual Studio C++ found'

# 2. Python packages, in the project's own environment
$venvPy = "$root\.venv\Scripts\python.exe"
if (-not (Test-Path $venvPy)) {
  Say 'making the Python environment (.venv) ...'
  if ($py.Name -eq 'py.exe') { & $py.Source -3 -m venv "$root\.venv" } else { & $py.Source -m venv "$root\.venv" }
  if (-not (Test-Path $venvPy)) { Fail 'could not make the Python environment' }
}
& $venvPy -m pip install --quiet --disable-pip-version-check -r "$root\ps3recomp\requirements.txt"
if ($LASTEXITCODE -ne 0) { Fail 'installing the Python packages failed' }
Say 'Python packages: ready'

# 3. the player's disc
$sfo = "$root\game\disc\PS3_GAME\PARAM.SFO"
if (-not (Test-Path "$root\game\disc\PS3_GAME\USRDIR")) { Fail "your extracted disc goes in $root\game\disc (the PS3_GAME folder)" }
if (-not ([System.Text.Encoding]::ASCII.GetString([System.IO.File]::ReadAllBytes($sfo)) -match 'BCUS98106')) { Fail 'the disc in game\disc is not Twisted Metal (BCUS98106, North America)' }
Say 'disc: Twisted Metal BCUS98106'

# 4-6. updates, the 1.06 program, the SPU programs
foreach ($s in @('setup_updates.py', 'setup_game.py', 'setup_spu.py')) {
  & $venvPy -I "$root\tools\$s" --root $root
  if ($LASTEXITCODE -ne 0) { Fail "$s did not finish" }
  Say "${s}: done"
}

# the new cars and the full cars the others are shown as, from the disc's own files (a player's setup does the same: tools\player\setup_player.py)
foreach ($s in @('newcars_assemble.py', 'othercars\othercars_assemble.py')) {
  if ($s -like 'newcars*' -and -not (Test-Path "$root\engine\newcars.pack") -and -not (Test-Path "$root\lab\cars\ship")) { continue }
  & $venvPy -I "$root\tools\$s" --root $root
  if ($LASTEXITCODE -ne 0) { Say "${s}: not all of the cars could be made; the game plays without them" } else { Say "${s}: done" }
}

# 7. Evil HD (the game's textures redrawn at 2x) on the graphics card while the game builds on the processor
$ev = $null; $evLog = "$root\runs\setup_evilhd.log"; $evSeen = 0
New-Item -ItemType Directory -Force "$root\runs" | Out-Null
if (-not $SkipEvilHd) {
  Say 'Evil HD: making the HD textures alongside the build (runs\setup_evilhd.log) ...'
  $ev = Start-Process -FilePath $venvPy -ArgumentList '-I', "`"$root\tools\setup_evilhd.py`"" -WorkingDirectory $root `
        -RedirectStandardOutput $evLog -RedirectStandardError "$evLog.err" -NoNewWindow -PassThru
}
function Show-EvilHd {
  if (-not (Test-Path $evLog)) { return }
  $lines = @(Get-Content $evLog)
  for ($i = $script:evSeen; $i -lt $lines.Count; $i++) { Say $lines[$i] }
  $script:evSeen = $lines.Count
}

# 8. build
if (-not $SkipBuild) {
  $log = "$root\runs\setup_build.log"; New-Item -ItemType Directory -Force "$root\runs" | Out-Null
  Say 'building the runtime (a few minutes) ...'
  cmd /c "`"$root\tools\build_runtime.bat`" > `"$log`" 2>&1"
  if ($LASTEXITCODE -ne 0) { Get-Content $log -Tail 15; Fail "the runtime build failed (log: $log)" }
  Say 'building the game (about an hour) ...'
  cmd /c "`"$root\tools\build_rust.bat`" >> `"$log`" 2>&1"
  if ($LASTEXITCODE -ne 0) { Get-Content $log -Tail 15; Fail "the build failed (log: $log)" }
  if (-not (Test-Path "$root\twistedmetal\build-rust\twistedmetal.exe")) { Fail 'the build made no twistedmetal.exe' }
  Say 'built: twistedmetal\build-rust\twistedmetal.exe'
}
$evil = 'skipped'
if ($ev) {
  Show-EvilHd
  if (-not $ev.HasExited) { Say 'Evil HD: still making textures; setup finishes when they are done' }
  while (-not $ev.HasExited) { Start-Sleep -Seconds 30; Show-EvilHd }
  $ev.WaitForExit(); Show-EvilHd
  if ($ev.ExitCode -eq 0) { $evil = 'made' }
  else {
    $evil = 'not made'
    if (Test-Path "$evLog.err") { Get-Content "$evLog.err" -Tail 5 | ForEach-Object { Say "  $_" } }
    Say 'Evil HD: not made this time (Calypso plays without it; running setup again carries on)'
  }
}
if ($SkipBuild) { Say 'prepared (the build was skipped: tools\build_runtime.bat, then tools\build_rust.bat)'; exit 0 }
Set-Content "$root\setup.json" ('{ "version": "01.06", "title": "BCUS98106", "evilhd": "' + $evil + '", "done": "' + (Get-Date -Format s) + '" }')
Say 'setup complete: Twisted Metal 1.06 is ready to play'
