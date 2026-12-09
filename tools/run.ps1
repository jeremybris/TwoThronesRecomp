# Unattended test run: starts the game, optionally with a timed input script (see src\common\keyboard.cpp),
# saves a picture of the game window at the given times and prints the log's errors.
#   powershell -File tools\run.ps1 [-Drive R:] [-Seconds 60] [-Script path] [-Shots 20,40] [-Name run] [-Build]
param([string]$Drive = 'R:', [int]$Seconds = 60, [string]$Script, [string]$Shots = '', [string]$Name = 'run', [switch]$Build, [switch]$Keep)
$root = "$($Drive.TrimEnd('\'))\"
$out = Join-Path $root 'out\build\release'
$log = Join-Path $out 'logs\twothrones.log'
$shotDir = Join-Path $root 'analysis\shots'
New-Item -ItemType Directory -Force $shotDir | Out-Null

if ($Build) {
    powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'env.ps1') -Drive $Drive cmake --build out\build\release *> (Join-Path $root 'analysis\build.log')
    if ($LASTEXITCODE) { Write-Output 'build failed, see analysis\build.log'; Get-Content (Join-Path $root 'analysis\build.log') | Select-String 'error' | Select-Object -First 15; exit 1 }
    # the DLL must be newer than the exe, or the game rebuilds it itself at start
    Remove-Item (Join-Path $out 'TwoThrones_built.txt') -ErrorAction SilentlyContinue
    (Get-Item (Join-Path $out 'TwoThrones.dll')).LastWriteTime = Get-Date
}

Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Pop3Win {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int l, t, r, b; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
}
'@

function Save-Shot($proc, $path) {
    $proc.Refresh()
    $h = $proc.MainWindowHandle
    if ($h -eq [IntPtr]::Zero) { Write-Output "shot: no window"; return }
    # calls into the game window (PrintWindow, SetWindowPos) can block on its thread, so copy the screen instead;
    # the game is borderless full screen by default
    $sb = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $r = New-Object Pop3Win+RECT
    $r.r = $sb.Width; $r.b = $sb.Height
    $bmp = New-Object System.Drawing.Bitmap $r.r, $r.b
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($sb.Location, [System.Drawing.Point]::Empty, $sb.Size)
    $w = [math]::Min(960, $r.r)
    $small = New-Object System.Drawing.Bitmap $bmp, $w, ([int]($r.b * $w / $r.r))
    $small.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose(); $small.Dispose()
}

Remove-Item $log -ErrorAction SilentlyContinue
Remove-Item (Join-Path $out 'captures') -Recurse -Force -ErrorAction SilentlyContinue  # no frames from an earlier run
$env:XBE_LOG_INFO = '1'  # info lines in the release log (local SDK patch in core/log.cpp)
$env:XBE_CAPTURE_DIR = 'captures'  # frames the script's "capture" lines save, under out\build\release\captures
if ($Script) { $env:POP3_INPUT_SCRIPT = (Resolve-Path $Script).Path } else { Remove-Item env:POP3_INPUT_SCRIPT -ErrorAction SilentlyContinue }
$p = Start-Process -FilePath (Join-Path $out 'TwoThrones.exe') -WorkingDirectory $out -PassThru
$sw = [System.Diagnostics.Stopwatch]::StartNew()
foreach ($t in ($Shots -split '[,; ]+' | Where-Object { $_ } | ForEach-Object { [int]$_ } | Sort-Object)) {
    $wait = [int]($t * 1000 - $sw.ElapsedMilliseconds)
    if ($wait -gt 0 -and $p.WaitForExit($wait)) { break }
    if ($p.HasExited) { break }
    Save-Shot $p (Join-Path $shotDir ("{0}_{1:000}s.png" -f $Name, $t))
}
$left = [int]($Seconds * 1000 - $sw.ElapsedMilliseconds)
if ($left -lt 1) { $left = 1 }
if ($p.WaitForExit($left)) {
    Write-Output ("exited after {0:0.0} s with code 0x{1:X8}" -f $sw.Elapsed.TotalSeconds, $p.ExitCode)
} else {
    Write-Output "still running after $Seconds s, closed"
    Stop-Process -Id $p.Id -Force
}
if (Test-Path $log) {
    $lines = Get-Content $log | Select-Object -Skip 22
    $lines | Where-Object { $_ -notmatch '^\[[ \d.]+\] error:   ' } | Select-Object -First 40
    $lines | Where-Object { $_ -match 'error:   ' } | Select-Object -First 26
}

# each captured frame's final image becomes analysis\shots\<name>_<n>.png; the rest of a capture is dropped unless -Keep
$n = 0
Get-ChildItem (Join-Path $out 'captures') -Directory -ErrorAction SilentlyContinue | Sort-Object Name | ForEach-Object {
    $bmpPath = Join-Path $_.FullName 'final.bmp'
    if (Test-Path $bmpPath) {
        $n++
        $img = [System.Drawing.Image]::FromFile($bmpPath)
        $png = Join-Path $shotDir ("{0}_{1}.png" -f $Name, $n)
        $img.Save($png, [System.Drawing.Imaging.ImageFormat]::Png)
        $img.Dispose()
        Write-Output "frame: $png"
    }
    if (-not $Keep) { Remove-Item $_.FullName -Recurse -Force }
}
