<div align="center">

**English** · [Deutsch](README.de.md) · [Español](README.es.md) · [Français](README.fr.md) · [Polski](README.pl.md) · [Português (Brasil)](README.pt.md) · [Українська](README.uk.md)

# SWGB Modern

**Play Star Wars: Galactic Battlegrounds on modern Windows and Linux, with widescreen, 60 fps, sharp text and zoom.**

[![Release](https://img.shields.io/github/v/release/kosherclerk/swgb-modern)](../../releases/latest)
[![Downloads](https://img.shields.io/github/downloads/kosherclerk/swgb-modern/total)](../../releases)
[![License: MIT](https://img.shields.io/github/license/kosherclerk/swgb-modern)](LICENSE)

[Install](#install) · [Features](#features) · [Performance](#performance) · [Mods](#mods) · [Help](#help) · [Docs](#documentation)

<img src="docs/img/enhanced.jpg" alt="A Clone Campaigns mission in widescreen with SWGB Modern" width="900">

</div>

<details>
<summary>See the same scene in the original game</summary>
<br>
<img src="docs/img/original.jpg" alt="The same mission at the original 800x600" width="900">
</details>

SWGB Modern works with the base game and Clone Campaigns, from GOG or Steam. You need your own copy of the game.

## Install

1. Download `SWGBModern.exe` from the [latest release](../../releases/latest). On Linux, download `SWGBModern-linux-x64` and make it executable (`chmod +x SWGBModern-linux-x64`).
2. Run it. It finds your game automatically, or you can select the folder yourself.
3. Choose your settings and click **PLAY**.

You need 64-bit Windows 10 or 11, or 64-bit Linux. On Linux, the launcher helps you [set up Wine](docs/Linux.md). The mod installs itself the first time you click Play. Always start the game from the launcher: it [works around problems](docs/HowItWorks.md#game-versions) of some versions. If you have both the GOG and the Steam version, choose one in the *Game folder* list. Each keeps its own settings.

The mod only adds files and never changes the game's own. If you already use another `ddraw.dll` or `dsound.dll`, it is kept as a backup. To remove the mod, click *Uninstall* in the launcher.

<details>
<summary>See the launcher</summary>
<br>
<img src="docs/img/launcher.png" alt="The Display tab of the launcher" width="700">
</details>

## Features

| | Original game on modern Windows | With SWGB Modern |
|---|---|---|
| **Display** | 4:3 only, up to 1280×1024 | Widescreen, borderless or windowed |
| **Frame rate** | 10–20 fps | Up to 60 fps at the same game speed |
| **CPU usage** | One core always at 100% | Near zero in menus, a few percent in battle |
| **Volume sliders** | Change the Windows volume | Only change the game volume |
| **Alt+Tab** | Wrong colors and crashes | Works, and can pause the game |

### Graphics
- **True widescreen** with a rebuilt command panel that fits the wider screen.
- **HD text** that is redrawn at your screen's resolution.
- **Smooth fog of war** instead of the original checkerboard pattern.
- **Zoom** from 200% down to 60%, with the mouse wheel or the keyboard. The interface stays the same size.
- **Large interface on 1440p and 4K.** Scale up only the panel and keep the wide view of the map.
- **Smooth scrolling** at 60 fps, or up to 165 fps on faster monitors.
- **Five upscaling filters**, from pixel-perfect to smooth. The mod picks the best one for your screen.
- **Six renderers:** Direct3D 10.1, 11 and 12, Vulkan, OpenGL and software. If one doesn't work on your PC, the mod switches to another.

<img src="docs/img/detail.jpg" alt="Left: original text and checkerboard fog. Right: HD text and smooth fog" width="800">

<details>
<summary>See the game zoomed out</summary>
<br>
<img src="docs/img/zoom.jpg" alt="The same mission zoomed out, with the panel at its normal size" width="900">
</details>

Prefer the original look? Choose the *Faithful* profile to get only the compatibility fixes, or *Enhanced* to turn on the visual improvements. You can change each option separately.

Want to keep the game or Expanding Fronts exactly as it is, but with a better picture? Choose *Only the picture* on the Play tab. The mod then only draws the game on your screen. You can choose this separately for each version.

### Sound and quality of life
- New audio engine with better sound quality. It follows your default Windows audio device.
- The mouse stays inside the game, in battles and in menus. Alt+Tab or the Windows key frees it.
- Intro videos work again. If Windows lacks the old codec, the launcher can convert them for you.
- Autosave for single-player games, and backups when you save over an existing game.
- Launcher in English, French, German, Polish, Portuguese, Spanish and Ukrainian.
- Hotkey editor in the launcher.
- Multiplayer check that finds different game files before they cause an out-of-sync error.
- Choose how much of the map you see, the same on any screen. In multiplayer, you can give all players the same view, so that a larger monitor is no advantage.
- Faster orders in multiplayer: units react after about 0.1 seconds instead of 0.4.
- Optional 4 GB memory mode.
- Built-in mod manager, with support for Expanding Fronts.

### Stability
- If a graphics driver keeps crashing the game, the mod switches to a different renderer.
- Changes to the game are made in memory only. Players with and without the mod can play together.
- Fixes for two bugs that could put network games out of sync, one with Gungans and one in Expanding Fronts.
- A fix for a crash in Expanding Fronts when another player joins your game.
- Crash dumps stay on your PC. Nothing is uploaded.

## Performance

This is the same mission at 4K, compared with [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) 7.1, a popular wrapper for old DirectDraw games. CPU usage is for a single core.

| | CPU in menus | CPU in battle | CPU while scrolling | GPU | FPS while scrolling |
|---|---:|---:|---:|---:|---:|
| cnc-ddraw | 100% | 99% | 98% | 2% | 9 |
| cnc-ddraw with its game speed limiter | 99% | 35% | 34% | 2% | 15 |
| **SWGB Modern**, original look | **3%** | **6%** | **6%** | 1% | 16 |
| **SWGB Modern**, widescreen at 60 fps | **2%** | **9%** | **17%** | 2% | **53** |
| **SWGB Modern**, all enhancements | **1%** | **12%** | **21%** | 3% | **52** |

cnc-ddraw supports hundreds of games and also runs on macOS and older versions of Windows. SWGB Modern supports only this game, which lets it add things a general wrapper can't. See the [full comparison](docs/Comparison.md) or the [test setup](docs/Performance.md).

## Mods

To add a mod, open the **Mods** tab, click *Add a mod...* and select the folder with its files. If the mod comes as an archive, extract it first. The mod then appears in the list of versions you can launch.

Each mod gets its own full copy of the game with separate saved games, so mods can't break your original game or each other. A copy takes about 0.8 GB plus the size of the mod. Removing a mod moves its copy to the Recycle Bin.

The launcher warns you if a mod contains damaged files or files made for Age of Empires II.

**Multiplayer:** everyone needs the same *rules code*, which is shown on the Mods tab. It is a checksum of the unit, AI and map data. If the codes differ, the game will go out of sync.

For Expanding Fronts, see [its own page](docs/ExpandingFronts.md).

## Help

- **The game doesn't start.** Try again. After two crashes in a row, the mod switches to another renderer. You can also choose one yourself on the Display tab.
- **The mod won't install.** If the game is in `Program Files`, run the launcher once as administrator.
- **LAN or IP games don't work.** Enable DirectPlay on the Fixes tab.
- **Something else is wrong.** Turn on *Diagnostics* on the Updates tab and press **Ctrl+Shift+F12** when it happens. Then attach the capture to a [GitHub issue](../../issues).

See [Troubleshooting](docs/Troubleshooting.md) for more.

**Shortcuts:** Alt+Enter toggles windowed mode. The mouse wheel or Ctrl+Plus and Ctrl+Minus zoom, if zoom is turned on, and Ctrl+Backspace returns to 100%. Any key skips an intro video, and Esc skips all of them.

## Documentation

| | |
|---|---|
| [Troubleshooting](docs/Troubleshooting.md) | Common problems and how to report a bug |
| [Settings](docs/Settings.md) | Every option in `SWGBModern.ini` |
| [Comparison](docs/Comparison.md) | How the mod compares with cnc-ddraw, dgVoodoo2 and DDrawCompat |
| [Performance](docs/Performance.md) | Benchmarks and how to run them |
| [Expanding Fronts](docs/ExpandingFronts.md) | Using the mod with Expanding Fronts |
| [Linux](docs/Linux.md) | Setup, with the commands for each Linux |
| [How the mod works](docs/HowItWorks.md) | Every feature and how it is made |
| [How multiplayer works](docs/Multiplayer.md) | Faster orders, lost messages, the same camera for all, and out-of-sync games |
| [How the original game works](docs/GameEngine.md) | What we found out about the engine: screens, timing, multiplayer and bugs |
| [Rendering](docs/Rendering.md) | How a frame gets from the game to your screen |
| [Color pipeline](docs/ColorPipeline.md) | The game's image formats, palettes and drawing functions |
| [Building and testing](docs/Development.md) | For developers |
| [Contributing](CONTRIBUTING.md) | How to help with the project |
| [Security policy](SECURITY.md) | How to report a security problem privately |

## License

MIT, see [LICENSE](LICENSE). SWGB Modern is not affiliated with Lucasfilm, LucasArts, Disney, Ensemble Studios or GOG. It contains no game files.
