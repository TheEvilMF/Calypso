# What a player downloads, from a built tree: publishes the launcher, then tools\make_release.py puts the folder together, looks through it and packs it. Nothing is uploaded.
#   tools\make_release.ps1 [-Out <new folder>] [-Tree <built tree>] [-Test] [-Zip] [-Setup] [-Dotnet <dotnet.exe>]
# -Tree   a tree whose C side was built with $env:TM_GAME_FILE = '1' (tools\pgo_c.bat). Default: the one this script lies in.
# -Setup  Calypso-Setup.exe: the package in one file for a player's double click (tools\make_setup.py)
# -Site   for the players' own update: upload\ (all that goes into the release on GitHub) and list.json go into this folder (tools\update_list.py signs it); -News 'one line', 'another line' says what is new
# -Test   uncommitted changes are allowed; "-test" stands in the version
param([string]$Out, [string]$Tree = (Split-Path $PSScriptRoot), [switch]$Test, [switch]$Zip, [switch]$Setup, [string]$Site, [string[]]$News, [string]$Dotnet = 'dotnet')
$Tree = (Resolve-Path $Tree).Path; if (-not $Out) { $Out = Join-Path $Tree ('runs\release\' + (Get-Date -Format 'yyyyMMdd-HHmm')) }
if (-not (Test-Path $Dotnet)) { $Dotnet = 'dotnet' }
$pub = Join-Path $Tree 'launcher\publish'; if (Test-Path $pub) { Remove-Item -Recurse -Force $pub }        # nothing old may stay in it
& $Dotnet publish (Join-Path $Tree 'launcher\Calypso.Launcher.csproj') -c Release -v quiet --nologo; if ($LASTEXITCODE) { 'make_release: the launcher was not built'; exit 1 }
$py = @("$Tree\.venv\Scripts\python.exe", "$Tree\..\..\..\.venv\Scripts\python.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1; if (-not $py) { $py = 'python' }
$a = @('--tree', $Tree, '--out', $Out); if ($Test) { $a += '--test' }; if ($Zip) { $a += '--zip' }; if ($Setup) { $a += '--setup', '--dotnet', $Dotnet }
if ($Site) { $a += '--site', $Site; foreach ($n in $News) { $a += '--news', $n } }
& $py -I -X utf8 (Join-Path $Tree 'tools\make_release.py') @a; exit $LASTEXITCODE
