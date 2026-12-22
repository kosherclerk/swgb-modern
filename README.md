<div align="center">

# SWGB Modern

**Star Wars: Galactic Battlegrounds on modern Windows: widescreen, 60 fps, sharp text, zoom, and no original file changed.**

[![Release](https://img.shields.io/github/v/release/kosherclerk/swgb-modern)](../../releases/latest)
[![Downloads](https://img.shields.io/github/downloads/kosherclerk/swgb-modern/total)](../../releases)
[![License: MIT](https://img.shields.io/github/license/kosherclerk/swgb-modern)](LICENSE)

[Install](#install) · [Features](#features) · [Performance](#performance) · [Mods](#mods) · [Problems](#problems) · [Docs](#documentation)

<img src="docs/img/enhanced.jpg" alt="A Clone Campaigns mission in widescreen with SWGB Modern" width="900">

</div>

<details>
<summary>The same moment in the original picture</summary>
<br>
<img src="docs/img/original.jpg" alt="The same mission at the original 800x600" width="900">
</details>

For the base game and Clone Campaigns, from GOG, Steam or disc. You need to own the game. Not affiliated with Lucasfilm, LucasArts, Disney, Ensemble Studios or GOG.

## Install

1. Download `SWGBModern.exe` from [Releases](../../releases/latest).
2. Run it from any folder. It finds the game, or you choose the game's folder.
3. Pick your settings and press **PLAY**. The mod installs itself at the first launch.

The mod is two DLLs and a settings file next to the game, so it also works when you start the game from GOG Galaxy or Steam. The launcher updates itself, can go back to any earlier version, and *Uninstall* removes everything it added.

## Features

| | Original on modern Windows | With SWGB Modern |
|---|---|---|
| **Screen** | switches the monitor to 4:3, up to 1280×1024 | borderless or windowed, true widescreen, any scale |
| **Movement** | 10 to 20 pictures per second | up to 60, same game speed, smooth camera |
| **Processor** | one core always at 100% | idles in menus, a few percent in battle |
| **Volume sliders** | change the Windows volume | change only the game |
| **Alt+Tab** | wrong colours, crashes | works, and can open the pause menu |

**Graphics**
- Direct3D 11, 12 and 10.1, Vulkan, OpenGL 3.3 or software rendering, with automatic fallback. Direct3D 12 and Vulkan are experimental: with some AMD drivers they use a lot of CPU in the menus. Software rendering is slow at 4K.
- In widescreen the command panel is rebuilt for the new width, or stays centred. Menus keep their 800×600 layout and are scaled.
- Filters from pixel-exact to smooth: Nearest, Sharp, Bilinear, and experimental Bicubic, Lanczos, FSR 1 and xBR.

**Optional enhancements** (off in the *Faithful* profile, on in *Enhanced*)
- **HD text**: interface text drawn at your screen's resolution, with the original layout.
- **Alternative text rendering** (instead of HD text; in neither profile): smoothed letters in the game's own resolution, part of its picture. It costs no extra CPU.
- **Smooth fog of war**: evenly darkened instead of a black checkerboard.
- **Mouse-wheel zoom** (separate switch): the battlefield from 125% down to 60%, while the panel keeps its size. Zooming out costs more CPU, because the game draws a larger battlefield.

**Sound and comfort**
- A new sound engine with clean resampling. It follows the Windows default device.
- The mouse stays on the game's screen while you play and is free in menus, when paused and in other programs.
- Intro videos play again. If Windows lacks the old codec, the launcher converts them with FFmpeg.
- An option for 4 GB of memory, applied to a copy of the game's program.
- Expanding Fronts and other mods beside the original game, switched with one click.

Everything on screen comes from your copy of the game; the mod ships no replacement art.

## Performance

Compared with [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) 7.1, a popular DirectDraw wrapper for old games, on the same mission at 4K:

| | CPU in menus | CPU in battle | CPU while scrolling | GPU | Pictures per second while scrolling |
|---|---:|---:|---:|---:|---:|
| cnc-ddraw | 100% | 99% | 98% | 2% | 10 |
| cnc-ddraw, game speed limiter on | 100% | 36% | 36% | 2% | 16 |
| **SWGB Modern**, same picture as cnc-ddraw | **1%** | **6%** | **5%** | 2% | 16 |
| **SWGB Modern**, 60 fps and widescreen | **2%** | **7%** | **16%** | 3% | **52** |
| **SWGB Modern**, every enhancement on | **2%** | **17%** | **37%** | 16% | **53** |

CPU is the share of one core. Method, more numbers and what costs how much: [docs/Performance.md](docs/Performance.md).

## Mods

On the launcher's **Mods** tab press *Add a mod...* and choose the folder with the mod's files (unpack an archive first). It may be laid out like the game (`Data`, `AI`, `Campaign`...) or hold loose `.dat` / `.drs` files. From then on the mod is in the list of versions to launch.

Every mod gets its own complete copy of the game (about 0.8 GB plus the mod's files) in `%LOCALAPPDATA%\SWGBModern\Mods` or a folder you choose, with its own saved games. The original game is only read. These are real copies on purpose: with links, a tool that writes to a linked file would change the original too. *Remove* moves the copy to the recycle bin.

Before copying, `.drs` and `genie*.dat` files are checked: files made for Age of Empires II or cut short are listed. The **rules code** shown for the selected version is a checksum of its unit, AI and map data. All players of a multiplayer game need the same one.

[Expanding Fronts](docs/ExpandingFronts.md) keeps its own engine changes and uses this mod for picture and sound.

## Problems

- **The mod can't be installed.** If the game is in `Program Files`, Windows may block writing there. Run the launcher once as administrator.
- **LAN or IP games don't start.** They need Windows' optional *DirectPlay* feature; the launcher can turn it on.
- **Something looks or runs wrong.** Turn on *Diagnostics* on the Updates tab and press **Ctrl+Shift+F12** when it happens. This saves a short video, pictures and a log, which *Open captures* shows. Attach them to an [issue](../../issues); nothing is sent by itself.

**Keys:** Alt+Enter switches between borderless and windowed, the mouse wheel zooms (if turned on), any key skips an intro video and Esc skips all.

## Documentation

| | |
|---|---|
| [Settings](docs/Settings.md) | every key of `SWGBModern.ini`, and diagnostics |
| [Performance](docs/Performance.md) | the comparison with cnc-ddraw and how it was measured |
| [How it works](docs/HowItWorks.md) | rendering, engine patches, HD text and alternative text, multiplayer safety |
| [Colour pipeline](docs/ColorPipeline.md) | how the engine draws, with addresses |
| [Expanding Fronts](docs/ExpandingFronts.md) | how it is built and how it runs with this mod |
| [Building and testing](docs/Development.md) | tools, build commands, test suite |

## Credits

The FSR filter implements the algorithm of AMD FidelityFX Super Resolution 1.0 (Copyright (c) 2021 Advanced Micro Devices, Inc., MIT licence); the xBR filter follows Hyllian's xBR shader (Copyright (c) 2011-2016 Hyllian, MIT licence).

## License

MIT, see [LICENSE](LICENSE).
