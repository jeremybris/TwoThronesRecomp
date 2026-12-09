# Boot loop for bring-up: runs the game for a while, and when the log reports an indirect call
# to code the recompiler did not find, adds that address to [functions] in config\game.toml,
# rebuilds and tries again. Stops at the first run that ends any other way.
#   powershell -File tools\bringup.ps1 [-Drive R:] [-Seconds 40] [-MaxRounds 20]
param([string]$Drive = 'R:', [int]$Seconds = 40, [int]$MaxRounds = 20, [switch]$Build)
$root = "$($Drive.TrimEnd('\'))\"
$out = Join-Path $root 'out\build\release'
$exe = Join-Path $out 'TwoThrones.exe'
$log = Join-Path $out 'logs\twothrones.log'
$toml = Join-Path $root 'config\game.toml'
$env_ps1 = Join-Path $PSScriptRoot 'env.ps1'

function Build-Game {
    powershell -NoProfile -ExecutionPolicy Bypass -File $env_ps1 -Drive $Drive cmake --build out\build\release *> (Join-Path $root 'analysis\build.log')
    if ($LASTEXITCODE) { Write-Output 'build failed, see analysis\build.log'; exit 1 }
    # the DLL must be newer than the exe, or the game rebuilds it itself at start
    Remove-Item (Join-Path $out 'TwoThrones_built.txt') -ErrorAction SilentlyContinue
    (Get-Item (Join-Path $out 'TwoThrones.dll')).LastWriteTime = Get-Date
}
if ($Build) { Build-Game }

for ($round = 1; $round -le $MaxRounds; $round++) {
    Remove-Item $log -ErrorAction SilentlyContinue
    $p = Start-Process -FilePath $exe -WorkingDirectory $out -PassThru
    $exited = $p.WaitForExit($Seconds * 1000)
    if (-not $exited) {
        Write-Output "round ${round}: still running after $Seconds s, closing it"
        Stop-Process -Id $p.Id -Force
        $p.WaitForExit()
        break
    }
    $text = if (Test-Path $log) { Get-Content $log } else { @() }
    $adds = @($text | Select-String -Pattern 'add (0x[0-9A-Fa-f]+) to \[functions\]' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Select-Object -Unique | Where-Object { [Convert]::ToUInt32($_, 16) -ge 0x11000 -and [Convert]::ToUInt32($_, 16) -lt 0x56C0C0 })
    if (-not $adds) {
        Write-Output "round ${round}: exited with code 0x$('{0:X8}' -f $p.ExitCode), no missing code-section function reported"
        break
    }
    $lines = [System.Collections.Generic.List[string]](Get-Content $toml)
    $at = $lines.IndexOf('[functions]')
    if ($at -lt 0) { throw '[functions] not found in game.toml' }
    foreach ($a in $adds) {
        if ($lines -notcontains "$a = `"`"") { $lines.Insert($at + 1, "$a = `"`"") }
    }
    Set-Content $toml $lines -Encoding ascii
    Write-Output "round ${round}: added $($adds -join ', '), rebuilding"
    Build-Game
}
Write-Output '--- log tail'
if (Test-Path $log) { Get-Content $log | Select-Object -Skip 22 | Select-Object -First 45 }

