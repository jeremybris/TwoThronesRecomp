# Test run that saves pictures of the game window itself (PrintWindow), overlay included, at the given times.
# Unlike run.ps1's -Shots it never copies the screen, so it works while the window is behind others.
#   powershell -File tools\ui_shots.ps1 [-Drive R:] -Script analysis\options.txt -Shots 76,85,93 [-Name ui] [-Build]
param([string]$Drive = 'R:', [string]$Script, [string]$Shots = '60', [string]$Name = 'ui', [switch]$Build, [switch]$KeepProfile)
$root = "$($Drive.TrimEnd('\'))\"
$out = Join-Path $root 'out\build\release'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Pop3Ui {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int l, t, r, b; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
'@
[Pop3Ui]::SetProcessDPIAware() | Out-Null
if ($Build) {
    powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'env.ps1') -Drive $Drive cmake --build out\build\release *> (Join-Path $root 'analysis\build.log')
    if ($LASTEXITCODE) { Write-Output 'build failed, see analysis\build.log'; Get-Content (Join-Path $root 'analysis\build.log') | Select-String 'error' | Select-Object -First 15; exit 1 }
    Remove-Item (Join-Path $out 'TwoThrones_built.txt') -ErrorAction SilentlyContinue
    (Get-Item (Join-Path $out 'TwoThrones.dll')).LastWriteTime = Get-Date
}
if (-not $KeepProfile) { Remove-Item -Recurse -Force (Join-Path $out 'hdd\E\UDATA\55530058\12BE13291118') -ErrorAction SilentlyContinue }
$env:XBE_LOG_INFO = '1'
if ($Script) { $env:POP3_INPUT_SCRIPT = (Resolve-Path $Script).Path } else { Remove-Item env:POP3_INPUT_SCRIPT -ErrorAction SilentlyContinue }
$p = Start-Process -FilePath (Join-Path $out 'TwoThrones.exe') -WorkingDirectory $out -PassThru
$sw = [System.Diagnostics.Stopwatch]::StartNew()
foreach ($t in ($Shots -split '[,; ]+' | Where-Object { $_ } | ForEach-Object { [double]$_ } | Sort-Object)) {
    $wait = [int]($t * 1000 - $sw.ElapsedMilliseconds)
    if ($wait -gt 0 -and $p.WaitForExit($wait)) { break }
    if ($p.HasExited) { break }
    $p.Refresh(); $h = $p.MainWindowHandle
    $r = New-Object Pop3Ui+RECT; [Pop3Ui]::GetClientRect($h, [ref]$r) | Out-Null
    if ($r.r -le 0) { continue }
    $bmp = New-Object System.Drawing.Bitmap $r.r, $r.b
    $g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
    [Pop3Ui]::PrintWindow($h, $dc, 3) | Out-Null; $g.ReleaseHdc($dc)
    $small = New-Object System.Drawing.Bitmap $bmp, 960, ([int]($r.b * 960 / $r.r))
    $path = Join-Path $root ("analysis\shots\{0}_{1}s.png" -f $Name, $t)
    $small.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    Write-Output "shot: $path ($($r.r)x$($r.b))"
    $g.Dispose(); $bmp.Dispose(); $small.Dispose()
}
if ($p.HasExited) { Write-Output ("exited with code 0x{0:X8}" -f $p.ExitCode) } else { Stop-Process -Id $p.Id -Force }
Remove-Item env:POP3_INPUT_SCRIPT -ErrorAction SilentlyContinue
Select-String -Path (Join-Path $out 'logs\twothrones.log') -Pattern 'menu:|error' | Select-Object -First 10 | ForEach-Object { $_.Line }
