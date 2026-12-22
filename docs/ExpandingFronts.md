# Expanding Fronts 1.5.5 vs. stock Clone Campaigns, and what SWGB Modern takes from it

## How EF is built

| Piece | What it is |
|---|---|
| `battlegrounds_x2.exe` | The CC 1.1 executable (same 2002-05-30 link stamp) with about 100 bytes of static code edits, renamed data paths (`*_x2.drs`, `genie_x2.dat`, registry key "Expanding Fronts") and a new `.patch` section that loads `efpatch.dll` at startup. |
| `efpatch.dll` (2025, MSVC 2015+ runtime) | Applies all EF engine changes in memory: resolution patch, 60 FPS, DirectWrite text, keydown hotkeys, fog patterns, large maps, editor unlocks, crash fixes. Settings live in `HKCU\…\Expanding Fronts\Configurator`. |
| `configurator.exe` (3 KB) | A stub that opens efpatch's settings dialog. Holding SHIFT at launch shows a "Select Game Version" prompt (CC or EF). |
| `wndmode.dll` + `wndmode.ini` | A third-party DirectDraw window-mode hook, used when "Window Mode" is enabled. |
| `widescrn_x2.drs` | Interface art for widescreen, from which EF makes `wide.drs` and `wide_p1.drs` for the chosen resolution at every start. |
| `crashrpt.dll`, `sendrpt.exe`, `dbghelp.dll` | The CrashRpt / Doctor Dump uploader. |
| Data (`*_x2.drs`, `genie_x2.dat`, AI, campaigns) | EF's content: new civs, units, art, sounds, maps, AI. This is EF's own work and isn't reused by SWGB Modern. |

## What the first run changes

The first program of EF to be opened, the game or the Configurator, shows "Preparing game files..." for about 10 seconds (that's why EF needs write access and free disk space). Observed in a fresh copy, every file compared before and after:

- It reads the game's `interfac`, `graphics` and `terrain` `.drs` files and their `_x1` versions and writes converted copies next to them: `interfac_p1.drs`, `graphics_x1_p1.drs` and so on, about 300 MB. They hold the same pictures in EF's colour palette. **The original files stay as they are**, and so do the executables.
- Then it writes `5` into `Data\palette`. With that marker EF never looks at the copies again. If one is missing or empty later, EF stops with "Could not initialize graphics system" or "Cannot load SLP ... from DRS", with any DirectDraw. Deleting `Data\palette` makes EF convert the files again.
- After that the Configurator changes only the registry and its log. *Restore Default Settings* is saved at once; *Cancel* does not undo it.
- EF's package itself replaces two of the game's files: `win32.dll` and `MUSIC\Track02.ogg`.

## EF's text and HD text

EF's *Alternative Text Rendering* puts jumps into Windows' own `TextOutA`, `DrawTextA`, `GetTextExtentPoint32A` and their wide versions, and draws with DirectWrite instead, **into the game's own picture, in the game's resolution**. From then on a text is ordinary pixels: when the game scrolls, darkens or covers it, that happens to the text as to everything else. Nothing has to be tracked, so nothing can be left behind.

HD text keeps the letters out of the picture and draws them over it in the screen's resolution. It is sharper wherever the picture is enlarged (in the 800x600 menus always), but the mod has to work out what is left of every text in each frame, and mistakes there are the leftovers and cut letters of earlier versions. The two are the same size when the game runs in the monitor's own resolution. SWGB Modern has its own version of EF's way as the second text option, *Alternative text rendering*, for every version of the game ([how it works](HowItWorks.md#alternative-text-rendering)). It uses no code of EF's and smooths in grey, so letters have no coloured edges.

## Measured on this machine (4K monitor at 150%, RX 9070 XT)

| | Stock CC | EF 1.5.5 as shipped | CC + SWGB Modern | EF + SWGB Modern |
|---|---|---|---|---|
| Display | Exclusive 800×600 mode switch | Exclusive mode switch (desktop changes resolution) | Borderless 4K, integer scaled | Borderless 4K, scaled |
| In-game resolution | 1280×1024 max | EF widescreen (1366×768 "Auto" here) | Real 1920×1080, centred stretched panel | EF widescreen |
| CPU in menus | ~100% of one core (busy loop) | ~80% of a core (33 s CPU in ~40 s) | ~3% | ~3% |
| Renderer | DirectDraw 8-bit (palette bugs) | DirectDraw (or wndmode GDI) | D3D10/11/12, OpenGL, Vulkan, Software | same |
| Volume sliders | Change Windows volume | Optional "Delink" (still loud) | Isolated virtual mixer | Isolated virtual mixer* |
| World redraw | 20 fps timer, 10 Hz view, 3 Hz minimap | 60 FPS option | 60 fps timer, 60 Hz view, 10 Hz minimap | EF's 60 FPS option |

\* `efpatch.dll` loads after our DLL and may install its own mixer hooks. Whichever installs last wins; both avoid touching the system volume.

## EF ideas adopted (reimplemented independently, no EF code or assets)

1. **60 FPS.** Three limits hold the original game at 20 fps. (a) The world update function (`0x61e7f0` in Clone Campaigns, unit positions and animation) returns early when less than 50 ms passed since the last update: `cmp eax,32h` at `0x61e92a` (base game `0x61acaa`). (b) The game screen throttles the main view to 100 ms (`0x4f2fd7`) and the minimap to 333 ms (`0x4f2f17`). (c) A 50 ms `WM_TIMER` (`SetTimer(hwnd, 1, 50)` at `0x4251c5`). EF's `battlegrounds_x2.exe` ships (a) as 16 ms; with EF's "Enable FPS" off, efpatch sets it to 32 ms. With it on, efpatch also sets the minimap to 100 ms and a 500-2000 ms panel refresh (`0x5ddb73`) to 100 ms (found by diffing EF's patched code in memory with the option on and off). SWGB Modern applies (a), (b) and (c) for `[Fixes] GameFPS=60`. Measured with a unit walking: 59.8 distinct frames/s (22.7/s at 20). Units move by elapsed time, so the in-game clock still advances at the same 1.5x "Normal" speed at 20 and 60 fps.
2. **Widescreen panel layout.** EF keeps the unit grid anchored left, the minimap and buttons anchored right, and widens the centre info panel. SWGB Modern now does the same at runtime: it rewrites the "Resolution Specific Rects" table (resource 53290) and generates wider panel SLPs in memory (EF ships its own redrawn panel art; SWGB Modern widens the game's own art along the plainest vertical path through the info panel, so the result looks like EF's without using EF assets). Nothing is written to disk, so there's no "first run" step and no permission problems. `[Widescreen] PanelStyle=stretch|center`.
3. **Auto resolution.** The launcher suggests the game resolution from the monitor and the chosen scale.
4. **Crash reports.** These are local minidumps in `Game\CrashDumps` instead of uploads, and are disabled under EF, which has its own reporter.
5. **Volume delink.** This is done more thoroughly than EF's option: a virtual mixer that routes the CD-music slider to the ogg player and the wave slider to the new audio engine.

## EF problems that SWGB Modern removes outright

These are from EF's own troubleshooting section:

- palette corruption (red/green pixels)
- flickering text boxes in fullscreen
- fog-of-war "interlace" artifacts from non-integer scaling
- stutter from GDI text on DirectDraw surfaces (our surfaces are system-memory DIBs, so `GetDC` is cheap)
- DPI blur or cropping
- needing compatibility modes
- "Cannot initialize graphics system"

## Running EF with SWGB Modern

- Easiest: the launcher's **Mods** tab, *Add a mod...*, and choose the unpacked EF package. EF then has its own copy of the game; installed over the original it would replace `win32.dll` and a music track there.
- By hand: copy `ddraw.dll`, `dsound.dll` and `SWGBModern.ini` next to `battlegrounds_x2.exe`. Let EF's resolution patch choose the in-game size.
- The launcher checks EF's settings before every start and offers presets when something clashes; *EF settings...* on the Play tab opens the same choice at any time and can put the old settings back.

| EF setting | With SWGB Modern |
|---|---|
| Window Mode | Has to be off. `wndmode.dll` hooks DirectDraw a second time and the game ends while starting. Started without the launcher, the mod says so and offers to turn it off. |
| Alternative Text Rendering | SWGB Modern's own text option (HD text or alternative text rendering) does nothing while it is on. The launcher offers to turn it off. |
| Resolution patch, 60 FPS, Large Text, Alternative Chat Box, fog patterns, Delink System Volume, Keydown Object Hotkeys | Work together (each tried on its own, with HD text on). |

- SWGB Modern recognises EF by the `.patch` section, so a renamed `battlegrounds_x1.exe` (the GameRanger setup) is still detected. Under EF it applies only the renderer, audio, input, DPI and volume layers, and reads (never changes) the engine's screen and pause state for the mouse lock and the menu on Alt+Tab. EF's own engine patches stay in charge.
- EF sets its window thread to DPI-unaware, which made Windows magnify and crop the image on scaled displays. SWGB Modern now creates the game window per-monitor DPI aware.

## EF ideas not adopted (yet)

- Keydown object hotkeys, the large-maps (640×640) experiment, scenario-editor unlocks and autosave, and EF's content and AI fixes. These are either game-content changes or need deeper engine work with multiplayer-sync risk.
- Changing the multiplayer turn length. The world update step (above) only acts in single player; in a network game the communication layer sets every step.
