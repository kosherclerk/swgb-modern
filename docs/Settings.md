# Settings

Everything is in `SWGBModern.ini` next to the game executable. The launcher edits this file; what you change by hand is kept.

Filter, scaling, window mode, VSync and the frame limit apply as soon as the file is saved, even while the game runs. A different renderer applies at the next start.

## [Display]

| Key | Default | Meaning |
|---|---|---|
| `Renderer` | `auto` | auto, d3d11, d3d12, d3d10, vulkan, opengl, software |
| `Mode` | `borderless` | borderless, windowed (Alt+Enter toggles in game) |
| `Monitor` | empty | monitor to run on, e.g. `\\.\DISPLAY2` (empty = primary; the launcher lists them) |
| `GameWidth` | `0` | in-game resolution (widescreen); 0 = original modes |
| `GameHeight` | `0` | see GameWidth |
| `ScaleMode` | `aspect` | aspect, integer, stretch |
| `Filter` | `nearest` | nearest, sharp, bilinear; experimental: bicubic, lanczos, fsr, xbrfsr |
| `Sharpness` | `50` | sharpening of the fsr filter, 0-100 |
| `VSync` | `1` | wait for the monitor before showing a frame |
| `MaxFPS` | `0` | 0 = monitor refresh rate when VSync is on |
| `LockCursor` | `1` | keep the mouse on the game's screen while playing; free in menus, when paused and in other programs |
| `WindowWidth` | `0` | windowed mode size; 0 = automatic |
| `WindowHeight` | `0` | see WindowWidth |
| `AllowTearing` | `1` | show frames without waiting for the monitor when VSync is off |

## [Widescreen]

| Key | Default | Meaning |
|---|---|---|
| `PanelStyle` | `stretch` | stretch (wide info panel, like Expanding Fronts) or center (original panel centred) |

## [Fixes]

| Key | Default | Meaning |
|---|---|---|
| `Widescreen` | `1` | use GameWidth x GameHeight in game (Clone Campaigns and base game) |
| `GameFPS` | `60` | battlefield redraw rate (original 20); game speed is unaffected |
| `MinimapRefreshMs` | `100` | original 333 |
| `SmoothScroll` | `1` | camera moves a little every frame instead of half-tile jumps 20 times a second |
| `ScrollSpeedPct` | `80` | camera speed with SmoothScroll (100 = exact scroll-speed setting) |
| `PauseOnFocusLoss` | `1` | open the game menu (pauses single player) when you switch to another program |
| `FastNetworkCheck` | `1` | no 2-3 s freeze when leaving a battle or its settings for the main menu |
| `IdleCPU` | `1` | stop the game from spinning a CPU core at 100% |
| `IdleWaitMs` | `2` | IdleCPU: longest wait between checks when the game has nothing to do (1-16) |
| `IsolateVolume` | `1` | in-game volume sliders no longer change the Windows volume |

## [Audio]

| Key | Default | Meaning |
|---|---|---|
| `Enabled` | `1` | 0 = use Windows DirectSound instead of the SWGB Modern engine |
| `Resampler` | `sinc` | sinc, cubic, linear |
| `Volume` | `100` | master volume in percent (0-200) |
| `LatencyMs` | `20` | length of the audio buffer in milliseconds |
| `Limiter` | `1` | soft limiter: loud scenes do not clip |

## [Enhancements]

| Key | Default | Meaning |
|---|---|---|
| `HDText` | `0` | HD text: interface text redrawn sharp at the screen resolution, same layout as the original |
| `AltText` | `0` | Alternative text rendering: smoothed letters in the game's own resolution, drawn into its picture. With `HDText=1` it does nothing; with both `0` the game's original letters are shown |
| `SmoothFog` | `0` | fog of war: full detail, evenly darkened instead of a black checkerboard |
| `FogBrightness` | `73` | fogged areas: percent of normal brightness |

## [Zoom]

| Key | Default | Meaning |
|---|---|---|
| `Enabled` | `0` | mouse-wheel zoom of the battlefield (needs widescreen) |
| `MaxOut` | `70` | furthest zoom-out in percent (40-100); lower = more map, more CPU |
| `MaxIn` | `125` | furthest zoom-in in percent (100-200) |
| `SnapAt100` | `1` | zooming through 100% stops there first |
| `StepPct` | `10` | zoom change per wheel notch, percent |

## [Video]

| Key | Default | Meaning |
|---|---|---|
| `PlayIntro` | `1` | play the intro videos (any key skips one, Esc skips all) |
| `Intros` | `xlogo1,xintro` | which videos to play, in order |

## [Debug]

| Key | Default | Meaning |
|---|---|---|
| `Log` | `0` | write `SWGBModern.log` |
| `Diagnostics` | `0` | detailed per-second log + capture key (saves video/stills/screenshot around the key press) |
| `CaptureKey` | `ctrl+shift+f12` | e.g. f12, ctrl+shift+f12, scrolllock (ctrl+f12 is the game's own Full Map Print) |
| `CaptureSeconds` | `3` | seconds kept before and after the key press (1-10) |
| `CaptureFps` | `30` | video frame rate of captures (5-60) |
| `CrashDumps` | `1` | save a dump to `CrashDumps` if the game crashes (never uploaded) |
| `DumpFrameSeconds` | `0` | every so many seconds, save the engine's 8-bit frame to `SWGBModern_frame.bmp` |

## Diagnostics

Turn on **Diagnostics** on the launcher's Updates tab. The log (`SWGBModern.log` in the game folder) then gets one line per second with the game's and the display's frame rates, the longest frame gap, CPU and memory, plus a `stutter` line whenever the game's frame loop stalls. Press **Ctrl+Shift+F12** while playing to save the 3 seconds before and after the key press to `Game\SWGBModern\captures\<date_time>\`: `clip.avi` (Motion-JPEG video), `frames\*.png` (4 stills per second), `screenshot.png` and `summary.txt` (stats, settings and the end of the log). Open the folder with **Open captures**.
