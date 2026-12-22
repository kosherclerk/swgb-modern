# Compared with other ways to run the game

Several projects make old DirectDraw games work on current Windows. They answer a different question than this mod. They ask: *how do hundreds of games run?* This one asks: *how does this game run best?*

What is said here about the others comes from their own descriptions (December 2026). Only cnc-ddraw was measured against this mod. The author of dgVoodoo2 has paused the project for now.

| | [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) | [dgVoodoo2](https://github.com/dege-diosg/dgVoodoo2) | [DDrawCompat](https://github.com/narzoul/DDrawCompat) | SWGB Modern |
|---|---|---|---|---|
| Made for | 2D games with DirectDraw, a long list that includes this one | games with Glide, DirectDraw and Direct3D up to 9 | games with DirectX 1 to 7 | this game and its mods |
| How it draws | its own DirectDraw on OpenGL, Direct3D 9 or GDI | its own version of the old interfaces on Direct3D 11 and 12 | leaves the work to Windows' own DirectDraw and corrects it | its own DirectDraw on Direct3D 10.1, 11, 12, Vulkan, OpenGL or the processor |
| Systems | Windows ME to 11, Wine on Linux, macOS and Android | Windows | Windows Vista to 11 | Windows 10 and 11 (64-bit, for the launcher) |
| Smoothing when enlarged | shaders you can exchange, many available | bicubic, Lanczos, whole pixels | see its wiki | seven fixed filters, FSR 1 and xBR among them |
| Knows the game's engine | special settings for many games | no | no | yes: widescreen panel, 60 fps, HD text, fog, zoom |
| Sound | no | no | no | own sound engine |
| Set up with | a configuration program | a configuration program | text files and an in-game menu | the launcher |

## When another one is the better choice

- **You play on Linux or macOS through Wine, or on Windows 7 or 8.** cnc-ddraw supports them. This mod is not tested there.
- **You want one tool for many old games.** Any of the three. This mod does nothing for other games.
- **You want your own shaders,** such as an imitation of a tube monitor. cnc-ddraw loads them; this mod's filters are fixed.
- **The game has 3D graphics.** Then dgVoodoo2 or DDrawCompat. Galactic Battlegrounds has none.

Use one at a time: each of them is a file called `ddraw.dll` in the game's folder.

## What knowing the engine gains

A general wrapper gets a finished picture from the game and can only enlarge it. Whatever is slow, coarse or 4:3 before that point stays so. This mod also changes a few places inside the game, in memory only and only in programs it recognises byte for byte.

| | General wrapper | SWGB Modern |
|---|---|---|
| Wide screen | black bars, or a stretched picture | the battlefield really is wider, the panel is rebuilt |
| Movement | the game's own 10 to 20 pictures per second | up to 60, at the same game speed |
| Text | enlarged with everything else | drawn again in the screen's resolution |
| Fog of war | a checkerboard, enlarged | evenly darkened, if you like |
| Waiting | the game keeps a core at 100% | the game sleeps until something is due |

In numbers, on the same mission at 4K (more in [Performance](Performance.md)):

| | CPU in menus | CPU in battle | Pictures per second while scrolling |
|---|---:|---:|---:|
| cnc-ddraw 7.1 | 100% | 99% | 10 |
| cnc-ddraw 7.1, game speed limiter on | 100% | 36% | 16 |
| SWGB Modern, same picture | 1% | 6% | 16 |
| SWGB Modern, 60 fps and widescreen | 2% | 7% | 52 |

The price is that the engine changes work only with the base game and Clone Campaigns 1.1. Expanding Fronts and changed programs get the renderers, filters, HD text and sound, but not widescreen, smooth fog or zoom from this mod.

## Expanding Fronts

Expanding Fronts is not an alternative but a companion: new civilisations, units and maps, with engine changes of its own. This mod gives it picture and sound and leaves its changes alone. Who does what is in [its own document](ExpandingFronts.md).
