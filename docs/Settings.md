# Settings

All settings are stored in `SWGBModern.ini`, next to the game executable. You can change them in the launcher or edit the file yourself.

Changes to the filter, scaling, window mode, VSync and frame rate limit apply as soon as you save the file, even while the game is running. Changing the renderer requires a restart.

## [Launcher]

| Key | Default | Meaning |
|---|---|---|
| `Defaults` | `3` | Used by the launcher only. It remembers that new default settings were applied once, so that your own choice stays. |
| `Size` | not set | Used by the launcher only. The *Size of the game* chosen on the Display tab: a percentage, `auto`, `custom` or `classic`. The game itself reads `GameWidth` and `GameHeight`. |

## [General]

| Key | Default | Meaning |
|---|---|---|
| `Use` | `everything` | `everything` uses all settings below. With `picture`, the mod only draws the game on your screen, and the game plays as it does without the mod. In the launcher, this is *What the mod changes* on the Play tab. |

`picture` treats these settings as off, without changing them in the file:

- `HDText`, `SmoothFog`, and `Enabled` under `[Zoom]` and `[Audio]`
- `Widescreen`, `GameFPS`, `SmoothScroll` and `IsolateVolume`
- `PauseOnFocusLoss`, `AutoSaveMinutes` and `SaveBackups`
- `FastTurns`, `FastBattleStart` and `FastNetworkCheck`

Fixes for crashes and for multiplayer games that go out of sync stay on.

## [Display]

| Key | Default | Meaning |
|---|---|---|
| `Renderer` | `auto` | Graphics API: `auto`, `d3d11`, `d3d12`, `d3d10`, `vulkan`, `opengl` or `software` |
| `Mode` | `borderless` | `borderless` or `windowed`. Alt+Enter toggles it in game. |
| `Monitor` | empty | Monitor to use, such as `\\.\DISPLAY2`. Leave empty for the primary monitor. |
| `GameWidth` | `0` | Width of the widescreen game resolution. `0` uses the original 4:3 modes. |
| `GameHeight` | `0` | Height of the widescreen game resolution |
| `ScaleMode` | `aspect` | `aspect` keeps the aspect ratio, `integer` only uses whole-number scales, `stretch` fills the screen |
| `Filter` | `auto` | `auto`, `nearest`, `sharp` or `bilinear`. Experimental: `bicubic`, `lanczos`. `auto` uses `nearest` when the picture is enlarged by a whole number, such as 2x, and `sharp` otherwise. |
| `VSync` | `1` | Sync frames to the monitor to prevent tearing |
| `MaxFPS` | `0` | Frame rate limit. `0` uses the monitor's refresh rate when VSync is on. |
| `LockCursor` | `1` | Keep the mouse inside the game while playing. It is released in menus, when paused and when you switch to another program. |
| `WindowWidth` | `0` | Window width in windowed mode. `0` sets it automatically. |
| `WindowHeight` | `0` | Window height in windowed mode |
| `AllowTearing` | `1` | Allow tearing when VSync is off, for the lowest input lag |

## [Widescreen]

| Key | Default | Meaning |
|---|---|---|
| `PanelStyle` | `stretch` | `stretch` widens the info panel, `center` keeps the original panel in the middle |

## [Fixes]

| Key | Default | Meaning |
|---|---|---|
| `Widescreen` | `1` | Use `GameWidth` × `GameHeight` in game. Works in Clone Campaigns and the base game, and in Expanding Fronts [if its own resolution patch is off](ExpandingFronts.md#widescreen-and-zoom). |
| `GameFPS` | `60` | Battlefield frame rate. The original is 20. Doesn't affect game speed. Set it to `165` to match a faster monitor, up to 165 Hz. The rate is always the monitor's refresh rate divided by a whole number, so `60` gives 72 fps at 144 Hz. |
| `MinimapRefreshMs` | `100` | How often the minimap updates, in milliseconds. The original is 333. |
| `SmoothScroll` | `1` | Scroll smoothly every frame instead of jumping half a tile at a time |
| `ScrollSpeedPct` | `80` | Scroll speed with `SmoothScroll`, as a percentage of the in-game setting |
| `PauseOnFocusLoss` | `1` | Open the game menu when you switch to another program. This pauses single-player games. |
| `FastTurns` | `1` | Faster orders in multiplayer. Units react about 0.1 seconds after an order instead of 0.4, and the jerky first seconds of a match are over sooner. The game speed stays the same. Only the player who creates the game needs it, but it works best when everyone has the mod. On a slow connection, the delay is longer. Has no effect in Expanding Fronts, where orders are already fast. |
| `AutoSaveMinutes` | `0` | Save single-player games every so many minutes of play, as `Autosave 1`, `Autosave 2` and so on. `0` turns it off. |
| `AutoSaveFiles` | `5` | How many autosaves to keep. The oldest one is replaced. |
| `SaveBackups` | `5` | When you save over an existing game, keep this many older versions of it in `SWGBModern\save backups`. To get one back, use *Restore a saved game...* on the Fixes tab. `0` turns it off. |
| `FastNetworkCheck` | `1` | Remove the 2–3 second freeze when returning to the main menu |
| `FastBattleStart` | `1` | Start a battle as soon as you click *Start Game*. The original game plays a tune first, and the screen stands still for 6–9 seconds. |
| `IdleCPU` | `1` | Stop the game from using 100% of a CPU core while idle |
| `IdleWaitMs` | `2` | Longest time the game sleeps when idle, from 1 to 16 ms. Used by `IdleCPU`. |
| `IsolateVolume` | `1` | Keep the in-game sliders from changing the Windows volume |

## [Audio]

| Key | Default | Meaning |
|---|---|---|
| `Enabled` | `1` | Use the mod's audio engine. `0` uses Windows' DirectSound. |
| `Resampler` | `sinc` | Resampling quality: `sinc` (best), `cubic` or `linear` |
| `Volume` | `100` | Master volume in percent, from 0 to 200 |
| `LatencyMs` | `20` | Audio latency in milliseconds. Increase it if the sound crackles. |
| `Limiter` | `1` | Prevent distortion when many sounds play at once |

## [Enhancements]

| Key | Default | Meaning |
|---|---|---|
| `HDText` | `0` | Redraw interface text at your screen's resolution |
| `SmoothFog` | `0` | Replace the fog of war's checkerboard pattern with smooth shading |
| `FogBrightness` | `73` | Brightness of fogged areas in percent. Used by `SmoothFog`. |

## [Zoom]

| Key | Default | Meaning |
|---|---|---|
| `Enabled` | `0` | Zoom the battlefield with the mouse wheel or the keys below. Requires widescreen. In Expanding Fronts [with its own resolution patch](ExpandingFronts.md#widescreen-and-zoom), you can only zoom in. |
| `MaxOut` | `70` | How far you can zoom out, from 40 to 100 percent. Lower values show more of the map but use more CPU. |
| `MaxIn` | `125` | How far you can zoom in, from 100 to 200 percent |
| `Start` | `100` | Zoom at the start of a battle, in percent, between `MaxOut` and `MaxIn` |
| `Camera` | empty | Multiplayer: the size of the screen whose view of the map everyone gets, such as `1366x768`. Empty means no limit. Works with `Enabled=0` too. See [below](#the-same-camera-for-all-players). |
| `ChosenMaxOut` | not set | Used by the launcher only. While `Start` is below 100, it remembers the zoom-out limit you chose. |
| `SnapAt100` | `1` | Stop at 100% and at `Start` when zooming past them |
| `KeyIn`, `KeyOut` | `ctrl+plus`, `ctrl+minus` | Keys that zoom in and out one step. The keys on the number pad work too. Leave one empty to turn it off. |
| `KeyReset` | `ctrl+backspace` | Key that returns to 100% |
| `StepPct` | `10` | Zoom step per wheel notch or key press, in percent |

**A large interface with a detailed battlefield.** On a 4K monitor, set `GameWidth` and `GameHeight` to 1920 × 1080 and set `MaxOut` and `Start` to `50`. The interface is twice as large as at 3840 × 2160, but the battlefield shows just as much detail. In the launcher, choose *Smaller, to see more of the map* under *Units on the map* on the Display tab.

Zoom only works while you play. When you open a menu or a window such as the objectives, the view goes to 100% and the wheel and keys do nothing. Your zoom comes back when you close it. While you type a chat message, the view stays as it is. Save Game and the scenario editor look the same as without zoom.

### The same camera for all players

A player with a larger resolution normally sees more of the map. If you set `Camera=1366x768`, nobody with the mod sees more of the map than a player with a 1366 × 768 screen. In the launcher, this is *Everyone sees at most* on the Display tab.

- The player who creates the game decides for everyone who has the mod. If that player has set nothing, your own setting still limits your own view.
- Everyone sees the same amount of the map, not the same rectangle. On a wide monitor, the view is wider and less tall.
- You can still zoom in, if zoom is turned on, but not further out than the limit.
- While a menu is open, the area around the allowed part of the map is black.
- A few seconds after the start, a chat message tells all players about the camera. About ten seconds later, a second one says whether everyone has it, and names the players who don't have the mod. The mod can't limit their view.
- If your game's resolution is smaller than the chosen size, you may see less than the others. To avoid that, let the player with the smallest resolution decide, or choose the same size in your own settings before the game.
- Single-player games are not affected.

## [Video]

| Key | Default | Meaning |
|---|---|---|
| `PlayIntro` | `1` | Play the intro videos. Any key skips one, Esc skips all of them. |
| `Intros` | `xlogo1,xintro` | Which videos to play, and in what order |

## [Debug]

| Key | Default | Meaning |
|---|---|---|
| `Log` | `0` | Write a log to `SWGBModern.log` in the logs folder. The previous one is kept as `SWGBModern.previous.log`. |
| `Diagnostics` | `0` | Turn on detailed logging and the capture key (see below) |
| `CaptureKey` | `ctrl+shift+f12` | Capture key, such as `f12`, `ctrl+shift+f12` or `scrolllock`. Avoid `ctrl+f12`, which the game uses to save a picture of the full map. |
| `CaptureSeconds` | `3` | Seconds to save before and after the key press, from 1 to 10 |
| `CaptureFps` | `30` | Frame rate of the captured video, from 5 to 60 |
| `CrashDumps` | `1` | Save a dump to `crash dumps` in the logs folder if the game crashes. Never uploaded. |
| `DumpFrameSeconds` | `0` | Save the game's 8-bit frame to `SWGBModern_frame.bmp` in the logs folder every N seconds. `0` turns it off. |
| `LogFolder` | empty | Another folder for logs, crash dumps and captures. The launcher sets it for versions on the Mods tab, so that everything ends up in one place. Empty means `SWGBModern\logs` in the game folder. |

## Diagnostics

Logs, crash dumps and captures are all in `Game\SWGBModern\logs`. Click **Open logs folder** on the launcher's Updates tab to open it.

Turn on **Diagnostics** on the launcher's Updates tab to help track down a problem.

**Log.** Once per second, the mod writes the game and display frame rates, the longest gap between frames, and CPU and memory usage to `SWGBModern.log`. It also adds a `stutter` line whenever the game stalls. With *Write a log file* alone, the log lists every time the game was busy for 100 ms or more, in menus too.

**Captures.** Press **Ctrl+Shift+F12** while playing to save the 3 seconds before and after the key press. Each capture is a folder in `captures` containing:

| File | Contents |
|---|---|
| `clip.avi` | Video (Motion JPEG) |
| `frames\*.png` | Four still images per second |
| `screenshot.png` | Screenshot |
| `summary.txt` | Statistics, settings and the end of the log |
