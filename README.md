# Prince of Persia: The Two Thrones - XBE Recomp

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

An unofficial native PC port of the original Xbox version of Prince of Persia: The Two Thrones
(US-088, title `0x55530058`, XDK 5849, Jade engine), made by static recompilation with
[Xbox XBE Recomp](https://github.com/TGP482/XboxXBERecomp).

No game files or generated code belong in this project. You supply your own disc image.

## How to play

You need your own copy of the original Xbox game (USA, Europe release): its disc image (`.iso`), or the
files extracted from it with `default.xbe` at the top.

- **With RecompLauncher:** install the release, pick your copy when asked, and press Play. The launcher
  runs the one-time setup (the game's code is built on your PC from your copy, about a minute on a fast
  PC) and shows the port's settings on the game's page.
- **Without it:** unzip the release, put your copy in its `assets` folder, and start `TwoThrones.exe`.
  The first start does the same setup behind a progress window.
- **On Linux:** RecompLauncher works the same way (install `clang` and `lld` first); without it, see [Linux](#linux) below.

### Launcher options

All off unless given; without them the game behaves as before.

| Option | What it does |
|---|---|
| `--game=<path>` | The copy to play: a disc image (`.iso`) or the folder with `default.xbe`, instead of `assets`. |
| `--data=<path>` | Where everything the game writes goes: settings, saves (`hdd`), logs, crash dumps, the built game code. The `RECOMPLAUNCHER_DATA` environment variable does the same. Without either it is the executable's folder. |
| `--prepare` | Builds the game code without a window, printing `progress 0.4 Text` lines, then exits (0 when it worked). A wrong copy prints `wrong-input game <reason>`. |

[`recomplauncher.json`](recomplauncher.json) tells RecompLauncher how to use these. `release.bat <version>`
puts it at the top of the release zip (`TwoThrones-v<version>-Windows-x64.zip`), and
`tools/linux_release.sh <version>` at the top of the Linux package (`TwoThrones-v<version>-Linux-x64.tar.gz`):
the one file serves both, naming `TwoThrones.exe` and `TwoThrones` as the program. The port has no updater
of its own.

## Layout

| Path | What it is |
|---|---|
| `assets/` | Your extracted game files (`default.xbe`, `pop3.bf`, `MEDIA`, `MENU`, `SOUND`, `VIDEO`, `shaders.bin`). Not distributable. |
| `sdk/` | Checkout of the Xbox XBE Recomp SDK (recompiler, kernel/D3D8/DirectSound runtime). |
| `config/game.toml` | Recompiler input: code sections, XDK symbol addresses, hooks. Written by `xbe_symbols`, then edited by hand. |
| `src/common/game_info.cpp` | Title, window name, settings file and runtime hooks. |
| `src/game/` | Game-specific function overrides and hooks. |
| `generated/` | Recompiled C++ (derived from the game, never commit). |
| `tools/xiso_extract.py` | Lists or extracts an Xbox disc image. |
| `tools/xbe_info.py` | Dumps XBE sections, library versions and kernel imports. |
| `tools/env.ps1` | Runs a command in the VS + Clang environment, optionally from a `subst` drive. |
| `patches/` | Changes this game needs in the SDK's runtime. |
| `analysis/` | Logs, the XBE dump, input scripts and status pictures. |

## Building

Needs Visual Studio 2022 (C++ desktop workload, Clang tools), CMake 3.25+, Ninja, Git and Python 3.

```powershell
python -I tools\xiso_extract.py "<your game>.iso" extract assets
```

If the project is in a short path (for example `C:\dev\pop3`), run `build.bat`.

Under a long path the build tree goes past Windows' 260 character limit. Map the project to a
free drive letter and keep the fetched dependencies in a short folder:

```powershell
powershell -ExecutionPolicy Bypass -File tools\env.ps1 -Drive R: cmake --preset release -DFETCHCONTENT_BASE_DIR=C:/short/path/pop3-deps
```

```powershell
powershell -ExecutionPolicy Bypass -File tools\env.ps1 -Drive R: cmake --build out\build\release
```

The executable is written to `out\build\release\TwoThrones.exe`. Remove the mapping with `subst R: /d`.

## Status

As of 2026-12-08 (D3D12, keyboard as pad 1): startup movies, title screen, profile creation, main
menu, difficulty select, the intro cinematic and the first level (the Babylon shore) all run, and
the game reaches the point where the Prince is under player control. Pictures of each stage are
in `analysis/shots/status_*.png`.

### Recomp settings menu

The game's **Options** screen (main menu and pause menu) shows a **Y Recomp Settings** prompt on its button
line; press **Y** there (R on the keyboard). **F1**, or **Back + Start** on the controller, opens the same overlay at any time
(`src/common/menu.cpp`). It works with mouse, keyboard or controller, and the game gets no input while
it is open. Settings are kept in `settings.toml` beside the exe. **Default**, at the bottom, sets every
setting of the menu back to what a new install has. On a controller, LB and RB change the page and B closes the menu.

A wide picture keeps the height of the 4:3 one and gains at the sides (`src/common/wide.cpp`). The game's own 16:9 mode,
which it replaces, zooms the camera out instead.

| Setting | Applies |
|---|---|
| Display mode (fullscreen, borderless, windowed), resolution | at once |
| Aspect ratio: auto (fills the screen, 16:9 to 32:9), widescreen 16:9, standard 4:3 | next start: the game reads it once at boot |
| Renderer: Direct3D 12, Vulkan or Direct3D 11 | next start |
| Field of view (80 to 140%), camera speed (20 to 100% of the game's own, which its camera does not go past), camera inversion | at once |
| HUD layout (edges of a wide picture, or where a 4:3 television has it), size (50 to 150%) and opacity | at once |
| Hold to skip films: hold A, B or Start for a moment to skip any film | at once |
| Fast loading: a loading screen closes once the level is loaded, not when its film has run out (under a second instead of six) | at once |
| Render resolution (50% to 200% of the output), anisotropic filtering, VSync, frame rate limit, frame rate display (the menu also shows the rate right now) | at once |
| Bloom: Off, Original, High, Very High | at once |
| Soft focus | at once |
| Console contrast | at once |
| HDR output, paper white (80 to 500 nits), peak brightness (400 to 4000 nits) | at once |
| Skip startup logos, skip story intro | next start |

**Quit Game**, beside Close, closes the game to the desktop after asking once (the answer starts on No). The
Xbox game has no quit of its own.

The prompt is drawn by the port, not by the game: the Options list itself (Sounds, Display, Camera,
Controls, Credits) comes from the game's menu data files (`assets/MENU/*.mgb`). The port knows the Options
page is up from the game's stack of open menu pages (see `OptionsPageUp` in `src/common/menu.cpp`).

Bloom is the game's own effect: it copies the parts of the picture marked to glow (fires, mostly) into a
work surface, shrinks and blurs them there and adds the result back. The setting picks the resolution of those
passes: Original is the console's (the work surface is 640x480), High twice that, Very High four times. Off
leaves out the draw that adds the result. The same setting sizes the game's soft focus passes.

Soft focus is a second effect of the game's: a small blurred copy of the picture blended over it by alpha, for
a hazy look. Turning it off leaves out that draw and the picture stays sharp. It is off by default. The setting
comes from the Sands of Time port, like Console contrast below.

Console contrast shows the game's gamma ramp, which darkens the shadows (level 16 becomes 7, 64 becomes 58) the
way the console did on its way to a television. It is on by default; off shows the picture as the game drew it. The setting comes from the Sands of Time port
(jeremybris/PrinceOfPersia-SoT-Recompiled), where the game sets the same ramp.

Depth precision: the game's vertex programs take the viewport's scale and offset from their own constants
(c-94 and c-95), not the library's (c-38 and c-37). The runtime's exact depth path only knew the library's, so
depth was computed by subtracting two nearly equal numbers and surfaces lying almost on each other flickered
(a window of the tower on the title screen). The patch makes the exact path accept the game's constants.

Stutter and speed (following the Warrior Within port): a shader or pipeline a 3D draw first needs during play
is made on background threads and that draw is left out for the few frames it takes, instead of the frame
waiting (`async_shaders` in settings.toml, on by default; 2D draws still wait). The pipelines made are listed in
`cache/pipelines.bin` and made again in the background at the next start. A colour surface the game draws to at
two sizes keeps both textures instead of making one again twice a frame, which took the render thread from
about 14 ms to 8 ms a frame in the first courtyard.

A pipeline whose shaders are already compiled is made at once (up to 4 ms a frame) instead of in the
background, so its draw is not left out: only a shader the game has never used on this PC still makes an
object appear a few frames late. Before this, a new mix of render states made the character blink out.

Shader seed (following the Sands of Time port): a release can carry `shaders.seed` and `pipelines.seed` beside
the executable, the compiled shaders and the pipeline list of a game played before the release was made. A new
install reads from them what its own `cache` lacks and makes the pipelines before the game goes on, with a
progress bar, so the first time something is drawn it is not left out (the character blinking out on a first run).
That is done again after an update of the seed or the graphics driver; other starts make them while the title starts. To record one, put an
empty file named `record-shaders.txt` beside `TwoThrones.exe` (or set `XBE_SHADER_RECORD`) and play: each time
the game starts and each time it closes, this PC's `cache` is written beside the executable as the two files,
added to a seed already there. Copy them to the `seed` folder of this repository and `release.bat` packs them.
A seed stays good until the SDK's shader generator changes; entries it no longer matches are skipped. Direct3D 12
only: the Vulkan and Direct3D 11 renderers have no shader cache.

Mods: the menu's Mods page lists the PoP Mod Manager's `.jtmod` files made for The Two Thrones, in the `mods` folder
beside the program: each is turned on or off for the next start (at first only Essential Fixes is on), and a button
opens the folder. The game's own files are never changed: the parts a mod replaces are put together in memory as the
game starts (`src/common/mods.cpp`). Mods are made from the PC version. Those that change the game's objects work here;
the ones that replace scripts, which the Xbox version has built into the program, or bring models, animations or whole
new files in the PC version's format can't be used, and the page says why. "Unbreakable Weapons" and "Restore enemy
dismemberment" change scripts too, and work because the port has the same changes of its own. Included, by Simulatte
(the first with dekamaru), from [SimulattePoPMods](https://github.com/kaminoer/SimulattePoPMods): The Two Thrones
Essential Fixes (in part: without its changes to scripts and models), Blood for sand enemies, Restore enemy
dismemberment, Tower Springboard Fix and Unbreakable Weapons.

The log's first line gives the port's version (`Port: v0.1.11`), so a report shows which release wrote it.
`version.txt` holds it; `release.bat <version>` sets it and rebuilds.

Particle sprites (the flames of the title screen) change picture 30 times a second at any frame rate: a
`[[hook]]` in the particle update (`sub_0042E0B0`, `ParticlePictureHeld` in `src/game/hooks.cpp`) holds that
step on the frames that do not begin a new 1/30 s of game time. `POP3_FAST_PICTURES=1` turns it off.

Ropes and chains move as they do at 30 frames a second at any frame rate: the amounts their code applies once a
frame are set for the frames there are (`sub_00074DA0`, `sub_00076370` and `sub_0041A5D0` in `src/game/hooks.cpp`).

Freeze watchdog: when the game has shown no new frame for 5 seconds, the runtime writes where every thread is
to `logs/twothrones.log` (lines starting `freeze:`) and a dump to `CrashDumps`, at most three times a run. It
cannot see a game that keeps showing the same picture. `XBE_NO_FREEZE_WATCH` turns it off.

Known problems and things not yet tested:
- The console ran the game at 30 frames a second with a time step fixed to that rate. Here the step follows the
  real frame time (a hook on `sub_000DB340`, after the Warrior Within port), so the game plays at the same speed
  at any frame rate and the frame rate limit decides: 30, 60, 120, 144, the monitor's rate or unlimited.
  `POP3_FIXED_STEP=1` in the environment keeps the console's step and its 30.
- Shaders are compiled the first time the game needs them, which shows as short stutters (bursts of up to
  half a second when a menu or level first appears). They are then kept in `cache\shaders` in the data
  folder, so later runs do not compile them again. Deleting that folder is safe.
- HDR was only run on an SDR display (with `XBE_HDR_FORCE`, Windows converting the picture back), so its real
  brightness and colour on an HDR screen were never seen. HDR needs "Use HDR" turned on in Windows for the display
  and the Direct3D 12 renderer. The game renders SDR: its picture is placed at paper white and only its
  brightest parts are stretched up to the peak; menus and the settings overlay stay at paper white.

- One of five test runs crashed (access violation) at the end of the fast-forwarded intro movie.
  It did not happen again; `XBE_BINK_FAST` is the likely cause, and the movie at normal speed was
  not re-tested after that.
- The settings menu was checked by picture only (prompt on the main menu's Options screen, Y opening it). The pause
  menu's Options screen was not checked. Quit Game was run with the keyboard (asked, No kept the game running, Yes closed it with exit code 0). Clicking through the rest, and
  changing resolution or display mode while the game runs, were not tested. The aspect ratio setting was tested
  through the settings file: both 16:9 and 4:3 reach the title and show movies.
- Actual play has not been tested: movement, combat, camera, checkpoints, loading a save.
- Sound has not been listened to. The log reports some DirectSound effects as "not reproduced".
- Only the D3D12 renderer was run.

### Linux

The port also runs as a native Linux program (x86-64): an SDL window, Vulkan for the picture, SDL for
sound and controllers.

**From a release:** unpack `TwoThrones-v<version>-Linux-x64.tar.gz` into a folder of its own, put your copy of the game (its
`.iso`, or the extracted files) in the `assets` folder, and start `./TwoThrones` from a terminal. The
first start builds the game's code from your copy with your system's `clang++` and `lld` (install them
first: `sudo apt install clang lld`, `sudo dnf install clang lld` or `sudo pacman -S clang lld`); it
takes a few minutes, prints its progress in the terminal, and happens once. The release needs glibc 2.39
or newer (Ubuntu 24.04, Fedora 40, Debian 13 and later) and a graphics card with a Vulkan driver.

**From source:**

```sh
python3 -I tools/xiso_extract.py "<your game>.iso" extract assets
./build.sh
out/build/linux/TwoThrones
```

`build.sh` lists the tools and packages it needs at its top, fetches the SDK and applies this project's
patch to it. `tools/linux_release.sh <version>` makes the release package, building inside an Ubuntu
24.04 root so the executables run on older systems than the build machine.

The game looks for `assets` beside the executable and in the folders above it; `--game <folder or
.iso>` names another copy. Settings, saves and logs are written beside the executable, or to the folder
given with `--data`.

What differs from Windows:

- Vulkan is the only renderer.
- No HDR output, texture packs or texture dumps.
- The first start has no progress window: progress is printed in the terminal.
- No boot splash.

It was brought up under WSL2 with a software Vulkan driver: the game starts, plays into the first level
and draws correctly there. It has not been run on a real Linux desktop with a graphics card yet, so
speed, fullscreen modes, controllers and sound are untested on real hardware.

`tools/linux_sync.sh`, `linux_errors.sh`, `linux_run.sh`, `linux_shot.sh` and `linux_keys.sh` are the
aids used for that bring-up: they copy the project from a Windows checkout into WSL, build it, and run
it with scripted input or real key presses.

### SDK patches

This game needs runtime changes that are not in the SDK checkout. They are kept as
`patches/xboxxberecomp-pop3.patch` (made against SDK commit `4a07436b`; the SDK is not part of this repository: `git clone https://github.com/TGP482/XboxXBERecomp sdk`, `git -C sdk checkout 4a07436b`, then apply it
with `git -C sdk apply ../patches/xboxxberecomp-pop3.patch`):

| Change | Why |
|---|---|
| Linux host (`*_linux.cpp`, `linux_compat.h`, `linux_types.h`, `#ifdef _WIN32` branches, CMake) | The SDK is Windows only: memory, threads, files, window, input, audio, DXC and the game-code library each get a Linux side, and the Windows-only files are left out of a Linux build |
| `D3DDevice_SetVertexShaderInputDirect` | The game binds every mesh's vertex buffers and layout through it. Without it meshes draw from the wrong buffer. |
| `D3DDevice_BeginPushBuffer`, `EndPushBuffer`, recorded `RunPushBuffer` | Static meshes are recorded once into a push buffer and replayed each frame. |
| XYZRHW vertices in Begin/End immediate mode | All 2D (menus, text, full-screen passes) is drawn this way. |
| Linear textures placed inside a render target's memory sample that target (`gpu/d3d12.cpp`, D3D12 only) | The glow passes shrink the frame into corners of one 640x480 surface and read them back as small textures. Read from memory instead, they gave a red haze in the level and dark bands on the title. Such a read stops at the edge of its part, as on the console: past it lies whatever an earlier effect left, which turned the picture's right, top and bottom edges white. |
| Depth texture smaller than the depth surface it lies in; colour surface without memory means a depth-only draw | The shadow maps are 512x512 views of a 1024x512 depth surface, drawn with a placeholder colour surface: one at the surface's address, a second starting 512 texels into its first row. Without this a light rectangle lay around the Prince; a second map read from the wrong place darkens walls in streaks. In all three renderers. |
| Device depth scale follows the depth buffer (`UpdateViewportConstants`) | The game's own viewport code reads the scale from the D3D device. It stayed at the 24 bit value, so the 16 bit shadow map was drawn out of range and stayed empty: a square of wrong shading followed the Prince. |
| Frame capture saves depth targets (`depth_*.bmp`) | Debug aid for the shadow map. |
| Scaled edges within a float's error of a whole pixel are that pixel (`ScaledEdge`) | At some render resolutions (70% of 720 rows) the picture's last row was cut off and stayed black. |
| Pre-transformed vertices take fog from specular alpha, or none | Matches the console; such vertices have no depth to compute fog from. |
| Frame capture lists target size, viewport and raw vertices | Debug aid for the two fixes above. |
| Startup logo movie skipped (`XBE_SKIP_MOVIES`) | `LOGORP.BIK`, the 13 second logo reel before the title, ends at once. The settings menu has switches for this and the story intro. Set `XBE_SKIP_MOVIES` to a comma list of file name parts to choose the movies yourself: `LOGORP,P3C_010` also skips the story intro after New Game, `none` plays everything. |
| `widescreen` setting (`app/settings.cpp`) | Forces 16:9 or 4:3 instead of following the output's shape. |
| The shape of a wide picture is set by the game's code (`app::g_wide_aspect`), and render targets are as wide as it (`app::TargetsAcross`) | A 16:9 picture was drawn on 4:3 targets and stretched, at three quarters of the screen's pixels across. |
| `xdk/movie_end.h` | Films run to their end at once: skipped by the player, or a loading screen's when the level is loaded. |
| `D3DDevice_UpdateOverlay` handler | The game's own code wrote video overlay registers the host does not have, and crashed in 4:3 mode. |
| `XBE_LOG_INFO=1` | Keeps the runtime's info lines in a release build's log. `tools\run.ps1` sets it. |
| `XBE_BINK_FAST=n` | Test aid: movies step `n` frames at a time, so the 4.5 minute intro ends sooner. |
| `XBE_HDR_FORCE=1` | Test aid: the HDR10 output path even when Windows HDR is off for the display. |
| `XBE_NO_SHADER_CACHE=1` | Test aid: compile every shader again instead of reading `cache\shaders` or the release's seed. |
| Shader seed (`shaders.seed`, `pipelines.seed`, `record-shaders.txt` or `XBE_SHADER_RECORD`) | Compiled shaders and the pipeline list shipped with a release, read where this PC's cache has nothing yet; see above. |

### Symbols added by hand

`xbe_symbols` found 163 of 243 XDK functions (`analysis/xbe_symbols.log`). These were added by
hand, each marked `# by hand` in `config/game.toml`:

| Symbol | Address | Why it was needed |
|---|---|---|
| `[functions] 0xEDE60` | | reached only through an indirect call |
| `BinkWait`, `BinkNextFrame` | `0x4F9690`, `0x4FA1C0` | the runtime's movie pacing calls them |
| `D3DDevice_BeginPush`, `D3DDevice_EndPush` | `0x4E95B0`, `0x4E95D0` | the game writes raw NV2A commands |
| `D3DDevice_DrawIndexedVerticesUP` | `0x4EF1A0` | not in the generated symbol list |
| `D3D_BlockOnNonSurfaceResource` | `0x4E9B70` | a vertex buffer lock must wait for draws that still read it |
| `D3DDevice_UpdateOverlay` | `0x4F2660` | see SDK patches |
| `[[hook]] 0x2ACD1` | | movies take the texture path in 4:3 mode too (`NoMovieOverlay` in `src/game/hooks.cpp`) |
| `D3DDevice_SetPalette` | `0x4E4540` | palettized textures had no colours: blocky white smoke and white characters in the intro |
| `D3DDevice_SetVertexShaderInputDirect` | `0x4E6B30` | see SDK patches |
| `D3DDevice_BeginPushBuffer`, `EndPushBuffer`, `RunPushBuffer` | `0x4F0630`, `0x4F06A0`, `0x4F0300` | see SDK patches |

Functions still at `0` trap if the game calls them.

## Test runs

`tools\run.ps1 -Drive R: -Seconds 300 -Script analysis\level1_fast.txt -Name run` starts the game,
plays a timed input script and saves the frames the script asks for to `analysis\shots`. The
script format is described at the top of `src\common\keyboard.cpp`. `analysis\level1_fast.txt`
creates a profile, starts a new game on Easy and captures the first level. It expects no existing
profile (delete the profile folder under `out\build\release\hdd\E\UDATA\55530058` first) and
`$env:XBE_BINK_FAST = '8'`.

Keyboard: WASD left stick, arrows d-pad, IJKL right stick, Space A, E B, Q X, R Y, Enter Start,
Backspace Back, Left Shift / Left Ctrl triggers, F / G white / black.

## Bring-up loop

`tools\bringup.ps1 -Drive R: -Build` rebuilds, runs the game for a while and, when the log names
a function the recompiler missed, adds it to `[functions]` and tries again. For any other crash,
read `out\build\release\logs\twothrones.log` and use `tools\xbe_dis.py assets\default.xbe ~<addr>`
on the return addresses it lists.

## License

This port is under the [MIT license](LICENSE). It is built on
[XboxXBE-Recomp](https://github.com/TGP482/XboxXBE-Recomp) by TGP482, also MIT.
The other libraries the program is built with keep their own licenses (`THIRD_PARTY.txt` in each release).

The license does not cover the mods in `mods/`, which belong to their authors, or anything that comes from the game
itself, which belongs to Ubisoft.
