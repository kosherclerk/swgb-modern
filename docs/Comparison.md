# Comparison with other wrappers

cnc-ddraw, dgVoodoo2 and DDrawCompat are general-purpose tools that get a wide range of old games running on modern Windows. SWGB Modern is built for one game, so it can go further with that game and is useless for any other.

The details about other projects come from their own documentation as of December 2026. Of the three, only cnc-ddraw has been benchmarked.

| | [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) | [dgVoodoo2](https://github.com/dege-diosg/dgVoodoo2) | [DDrawCompat](https://github.com/narzoul/DDrawCompat) | SWGB Modern |
|---|---|---|---|---|
| **Supports** | Many 2D DirectDraw games, including this one | Glide, DirectDraw and Direct3D games up to Direct3D 9 | DirectX 1–7 games | Galactic Battlegrounds and its mods |
| **Approach** | Reimplements DirectDraw using OpenGL, Direct3D 9 or GDI | Reimplements the old APIs using Direct3D 11 and 12 | Keeps Windows' own DirectDraw and fixes its problems | Reimplements DirectDraw using Direct3D 10.1/11/12, Vulkan, OpenGL or the CPU |
| **Platforms** | Windows ME to 11, and Wine on Linux, macOS and Android | Windows | Windows Vista to 11 | 64-bit Windows 10 and 11 |
| **Upscaling** | Custom shaders | Bicubic, Lanczos, integer | See its wiki | Seven built-in filters, including FSR 1 and xBR |
| **Game-specific features** | Compatibility settings for many games | No | No | Widescreen interface, 60 fps, HD text, smooth fog, zoom |
| **Audio** | No | No | No | Yes |
| **Configuration** | Config tool | Config tool | Text files and in-game overlay | Launcher |

dgVoodoo2's author has currently put the project on hold.

## When to use something else

- **You're on Linux, macOS or an older version of Windows.** Use cnc-ddraw. SWGB Modern isn't tested there.
- **You want one tool for all your old games.** Any of the other three will do.
- **You want custom shaders, such as a CRT effect.** cnc-ddraw supports them. SWGB Modern doesn't.

Only use one at a time. They all install a file called `ddraw.dll` in the game folder.

## Why make one just for this game?

A general wrapper receives finished frames from the game and scales them up. It can't make the battlefield wider or the animation smoother, because that's decided inside the game.

SWGB Modern also patches the game itself. The patches are applied in memory and only to executables it recognizes.

| | General wrapper | SWGB Modern |
|---|---|---|
| **Widescreen** | Black bars or a stretched image | A wider view of the battlefield and a rebuilt interface |
| **Frame rate** | The game's original 10–20 fps | Up to 60 fps at the same game speed |
| **Text** | Scaled up with the rest of the image | Redrawn at your screen's resolution |
| **Fog of war** | Checkerboard pattern | Optional smooth shading |
| **Idle CPU use** | The game keeps one core at 100% | The game sleeps when it has nothing to do |

Here is the same mission at 4K. CPU usage is for a single core:

| | CPU in menus | CPU in battle | FPS while scrolling |
|---|---:|---:|---:|
| cnc-ddraw 7.1 | 100% | 99% | 10 |
| cnc-ddraw 7.1 with its game speed limiter | 100% | 36% | 16 |
| SWGB Modern, original look | 1% | 6% | 16 |
| SWGB Modern, widescreen at 60 fps | 2% | 7% | 52 |

See [Performance](Performance.md) for the full results and test setup.

The downside is that the engine patches only work with the base game and Clone Campaigns 1.1. In Expanding Fronts or a modified executable you still get the renderers, filters, HD text and audio, but not this mod's widescreen, smooth fog or zoom.

## What about Expanding Fronts?

Expanding Fronts is a content mod with new civilizations, units and maps, so it isn't a competitor. The two work well together: Expanding Fronts keeps its own engine changes, while SWGB Modern handles graphics and sound. See [Expanding Fronts](ExpandingFronts.md) for details.
