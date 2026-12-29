@echo off
set "GAME_EXE=TwoThrones"
cd /d "%~dp0"
rem the version names the zip, as launchers pick a download by it: release.bat 0.1.0
set "VERSION=%~1"
if not defined VERSION (echo Usage: release.bat ^<version^>, for example release.bat 0.1.0 & exit /b 1)
set "ZIP=%GAME_EXE%-v%VERSION%-Windows-x64.zip"
set "OUT=out\build\release"
rem the Visual C++ runtime beside the executable, so a fresh Windows install needs nothing more
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
for /d %%v in ("%VSDIR%\VC\Redist\MSVC\1*") do for /d %%c in ("%%v\x64\Microsoft.VC*.CRT") do set "VCRUNTIME=%%c"
if not exist "%VCRUNTIME%\vcruntime140.dll" (echo Visual C++ runtime not found: install Visual Studio with the C++ workload & exit /b 1)
if not exist "%OUT%\%GAME_EXE%.exe" call build.bat || exit /b 1
rem the version goes into the executable (the log gives it): version.txt holds it, and the build takes a change up
set "BUILT="
if exist version.txt set /p BUILT=<version.txt
if not "%BUILT%"=="%VERSION%" >version.txt echo %VERSION%
powershell -NoProfile -ExecutionPolicy Bypass -File tools\env.ps1 -Drive "" cmake --build "%OUT%" || exit /b 1
rem the configure step writes where the SDK is
if not exist "%OUT%\sdk_dir.txt" cmake --preset release >nul || exit /b 1
if not exist "%OUT%\sdk_dir.txt" echo %OUT%\sdk_dir.txt was not written, update the SDK. && exit /b 1
set /p SDK=<out\build\release\sdk_dir.txt
del /q "%ZIP%" 2>nul
rem an empty assets folder beside the exe, where the game (files or .iso) goes
rd /s /q "%OUT%\release" 2>nul
mkdir "%OUT%\release\assets"
rem only the runtime DLLs the executables import; xbe_recomp.exe needs its own copy, Windows only looks beside the
rem exe it starts
del /q "%OUT%\compiler\*.dll" 2>nul
for %%f in (msvcp140 vcruntime140 vcruntime140_1) do copy /y "%VCRUNTIME%\%%f.dll" "%OUT%\compiler\" >nul
rem the compiler folder without its work folder: no game code goes in the zip, the first start builds it
rem recomplauncher.json at the top of the zip, beside the executable: RecompLauncher reads it from the release
rem the shader seed, when one was recorded (seed\shaders.seed and seed\pipelines.seed, see the README): beside the
rem executable, where a new install reads the compiled shaders and pipeline list from
set "SEED="
if exist seed\shaders.seed if exist seed\pipelines.seed set "SEED=.\seed\shaders.seed .\seed\pipelines.seed"
rem the mods folder, for the menu's Mods page
7z a "%ZIP%" %SEED% .\mods .\recomplauncher.json ".\%OUT%\%GAME_EXE%.exe" ".\%OUT%\release\assets" ".\%OUT%\compiler" ".\%OUT%\dxcompiler.dll" ".\%OUT%\dxil.dll" .\README.md .\LICENSE "%SDK%\THIRD_PARTY.txt" "%VCRUNTIME%\msvcp140.dll" "%VCRUNTIME%\vcruntime140.dll" "%VCRUNTIME%\vcruntime140_1.dll" -xr!work
