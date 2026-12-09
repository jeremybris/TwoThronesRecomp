# Runs a command from the project root inside the VS + Clang + CMake + Ninja environment.
#   powershell -File tools\env.ps1 [-Drive R:] <command line>
#
# -Drive maps the project root to a drive letter with subst first. That is needed when
# the project sits under a long path, because the build tree goes past Windows' 260
# character limit otherwise. A letter that is already mapped somewhere else is refused.
param(
    [string]$Drive = $env:POP3_DRIVE,
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Command
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path.TrimEnd('\')

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio with the C++ tools was not found.' }

$work = $root
if ($Drive) {
    $Drive = $Drive.TrimEnd('\')
    $mapped = @{}
    foreach ($line in (subst)) {
        if ($line -match '^(\w:)\\: => (.+)$') { $mapped[$Matches[1].ToUpper()] = $Matches[2].TrimEnd('\') }
    }
    $key = $Drive.ToUpper()
    if (-not $mapped.ContainsKey($key)) {
        if (Test-Path "$Drive\") { throw "$Drive is a real drive, pick another letter." }
        subst $Drive $root
        if ($LASTEXITCODE) { throw "subst $Drive failed." }
    } elseif ($mapped[$key] -ne $root) {
        throw "$Drive is already mapped to $($mapped[$key]), pick another letter."
    }
    $work = "$Drive\"
}

$llvm = @("$vs\VC\Tools\Llvm\x64\bin")
if (Test-Path "$env:ProgramFiles\LLVM\bin\clang++.exe") { $llvm = @("$env:ProgramFiles\LLVM\bin") + $llvm }
$env:PATH = ($llvm -join ';') + ';' + $env:PATH

# import the VS developer environment into this process
$ErrorActionPreference = 'Continue'
$stub = Join-Path $env:TEMP "pop3_vsenv_$PID.cmd"
Set-Content $stub "@call `"$vs\Common7\Tools\VsDevCmd.bat`" -arch=amd64 -host_arch=amd64 >nul`r`n@set" -Encoding ascii
foreach ($kv in (cmd /d /c $stub)) {
    if ($kv -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
}
Remove-Item $stub
$env:PATH = ($llvm -join ';') + ';' + $env:PATH

# git resolves a subst drive back to the real path, so let it use long paths (this process only)
$env:GIT_CONFIG_COUNT = '1'
$env:GIT_CONFIG_KEY_0 = 'core.longpaths'
$env:GIT_CONFIG_VALUE_0 = 'true'

Set-Location $work
$exe = $Command[0]
$rest = @($Command | Select-Object -Skip 1)
& $exe @rest
exit $LASTEXITCODE
