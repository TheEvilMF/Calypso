# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# Runs a build script whose cargo step can lose a crate to a rustc crash under parallel load
# (STATUS_ACCESS_VIOLATION; the same crate compiles alone): on such a failure the crate is built
# by itself through the same script (TM_PKG, so the flags are identical and cargo keeps the
# result) and the build is started again.
#   cargo_retry.ps1 -Bat <script> [-Arg gen|use] -Log <file>
param([Parameter(Mandatory=$true)][string]$Bat, [string]$Arg = '', [Parameter(Mandatory=$true)][string]$Log)
$env:TM_PKG = $null
for ($try = 1; $try -le 60; $try++) {
  cmd /c "`"$Bat`" $Arg > `"$Log`" 2>&1"
  if ($LASTEXITCODE -eq 0) { "build ok after $try attempt(s)"; $global:LASTEXITCODE = 0; return }
  $m = Select-String -Path $Log -Pattern 'could not compile `(ppu_\d+)`' | Select-Object -First 1
  $crash = Select-String -Path $Log -Pattern 'STATUS_ACCESS_VIOLATION|STATUS_STACK_OVERFLOW|STATUS_NO_MEMORY' -Quiet
  if (-not $m -or -not $crash) { "build failed and it is not a compiler crash (see $Log)"; $global:LASTEXITCODE = 1; return }
  $crate = $m.Matches[0].Groups[1].Value
  "attempt ${try}: rustc died on $crate; building it alone"
  $env:TM_PKG = $crate
  $one = 1
  for ($k = 1; $k -le 4 -and $one -ne 0; $k++) {      # the lone build can die the same way: a few goes
    if ($k -gt 1) { Start-Sleep 15 }
    cmd /c "`"$Bat`" $Arg > `"$Log.one`" 2>&1"
    $one = $LASTEXITCODE
  }
  $env:TM_PKG = $null
  if ($one -ne 0) { "$crate fails alone too (see $Log.one)"; $global:LASTEXITCODE = 1; return }
}
"gave up after 60 attempts"; $global:LASTEXITCODE = 1
