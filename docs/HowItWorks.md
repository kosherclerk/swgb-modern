# How it works

SWGB Modern consists of two DLLs and a launcher. The game loads the DLLs from its own folder in place of the Windows versions:

- `ddraw.dll` handles graphics, input and the engine patches.
- `dsound.dll` handles sound.

## Rendering

The game draws 8-bit frames with the CPU. The mod uploads them to the graphics card, converts them to full color and scales them to your screen. See [Rendering](Rendering.md) for the full picture.

The mod also hooks the window and mouse functions, so the game always thinks it is running at its own resolution.

## Engine patches

All patches are applied **in memory**. The mod checks the original bytes first and only patches executables it recognizes: Clone Campaigns 1.1, the base game and [Expanding Fronts](ExpandingFronts.md).

**Widescreen.** The mod hooks the engine's resource loader to rewrite the interface layout and create wider panel art on the fly. Nothing is written to the game's data files. To widen the panel, it looks for the plainest vertical path through the info panel and stretches the art there, so that no decoration gets cut or repeated. The path is found with dynamic programming over color differences. The panel's picture is chosen by civilization at every size. Above 1600x1200 the engine would look for a different set of pictures, which the original games don't have.

**Smooth scrolling.** The original engine only moves the camera in steps of at least half a tile. The mod instead moves it by the same whole number of pixels every frame. The camera position is aligned to 2 pixels, which matches the fog's checkerboard pattern, or to 1 pixel with smooth fog. The original uses 8. Slopes also no longer shift the view while scrolling.

**Keyboard fix.** The engine treats any undefined bit in a key's state as "pressed", which could make the map scroll by itself. `GetKeyboardState` now returns only the two defined bits.

**Smooth fog.** The mod wraps the engine's sprite blitter. Instead of covering fogged sprites and terrain with a black checkerboard, it draws them in full and then darkens them using a palette lookup table.

**Autosave.** The engine contains an unused autosave. The mod turns it on for single-player games, keeps a fixed number of files, and counts only the time you actually play. Recorded games aren't saved while you watch them.

**Saved game backups.** Before the game overwrites a file in `SaveGame`, the mod copies the old one to `SWGBModern\save backups`. Autosaves and recorded games are left out.

**Zoom keys.** They move the zoom in the same steps as the wheel and only while you play, not in menus or while you type a message.

**Frame rate.** The original redraws the battlefield 10 times and moves the units at most 20 times per second. The mod does both once for every picture shown, so each picture has something new at 60, 75 or 144 Hz. Above 100 pictures per second, the units move for every second one.

**Full screens with zoom on.** To zoom out, the game has to draw a picture larger than your screen. Save Game and the scenario editor would fill all of it, with tiny text or with buttons outside the part you see. The mod gives them the size of your screen instead (`0x4b7970` in Clone Campaigns sets the size of every screen) and shows only that corner of the picture.

## Multiplayer

In a multiplayer game, every PC runs the same simulation, so the mod must not change it. The faster update rate set by `GameFPS` only applies in single player. In network games, the engine's communication layer controls each step, and the 50 ms limit that the mod changes is never reached (`0x61e906` in Clone Campaigns).

The PCs only send each other orders. To notice differences, the engine regularly compares sums over the world of each player and ends the game when they don't match. The mod reads those sums and writes the result to its log, but never changes them. Autosave stays off in network games.

**Delay.** A multiplayer game runs in turns, and an order is carried out two turns later. The PC of the player who created the game (the host) decides how long a turn is and tells the others. In the original, a turn is never shorter than 270 ms, however good the connection is. Each match even starts with turns of 900 ms, for about 16 seconds.

The `FastTurns` option changes that, and it is on by default. The host measures how long the messages of the others take and makes the turns just long enough (`0x447fc0` in Clone Campaigns):

| | One turn |
|---|---|
| Original | 270 ms or more |
| `FastTurns`, some players without the mod | 54 ms on a good connection |
| `FastTurns`, everyone has the mod | 27 ms on a good connection |

The game speed stays the same. That takes extra work, because every turn in the original has one step more than its length says. In a long turn nobody notices, but with short turns the game would run up to 60% too fast. The host therefore holds it at the original pace.

With short turns, the game also doesn't wait for the screen after each picture. Otherwise it would notice messages up to 17 ms late at 60 Hz, on every PC, and the turns would have to allow for that.

**Lost messages.** When a message gets lost, the original sends it again after the usual time plus half a second (`0x438dd0`), and until then everyone waits. The mod measures how long the other PCs take to confirm a message. When a confirmation is late compared with that, it sends the message again right away. If a player is far away, it doesn't even wait for that and sends an unconfirmed message again after 30 ms, or up to three times within 75 ms on a connection that has just lost something. A PC without the mod can't do this, so the mod asks it for a message that is late. None of this confuses the original: the messages are numbered, and it ignores the ones it already has (`0x435359`). It works with and without `FastTurns`. Expanding Fronts has its own solution, and the mod leaves that alone.

**Less traffic.** The original confirms every message with a packet of its own (`0x438c10`), so with short turns half of all packets are confirmations. When both players have the mod, that isn't needed: each PC sends a message every turn anyway, and 7 of its 24 bytes are never used. The mod puts the confirmation there. One confirmation covers all earlier messages too, so a lost one doesn't matter. The mod also sends fewer copies then, because the other PC asks for a message that is missing. On a local network, this halves the number of packets, and on a connection that loses messages it saves more than half. Players without the mod, or with version 2.1.0 or older, still get separate confirmations.

**Switching away.** In the original, the game of a player who switches to another program only gets a few steps per second, and everyone else may have to wait for it. The mod keeps a multiplayer game running at full speed in the background (`0x425e93`).

**The same camera for all.** With [`Camera`](Settings.md#the-same-camera-for-all-players), the mod of the player who created the game sends a chat message with the size (`0x438140` in Clone Campaigns), and the other mods recognize it. They answer that player with a message that the mod hides from the chat. Chat works in every version of the game, isn't part of the simulation, and shows players without the mod what was agreed on. The mod then sets the zoom so that the battlefield shows as many of the game's pixels as on a screen of that size.

**Gungans.** The original game has a fault that can put a match with Gungans out of sync from the first second. While each PC creates the random map, it places the ground under its own player's buildings too early. For Gungans, that ground is shallow water. One PC can then put a fish next to the command center where the others can't, and the maps are different. The mod places that ground only when the map is finished (`0x557c10` and `0x5c9df0` in Clone Campaigns). The result is the same map that the other PCs create, so it works even if they don't have the mod. A Gungan player without the mod can still cause the fault.

**Expanding Fronts.** It has a fault of its own that can put a match out of sync. See [Why network games lost sync](ExpandingFronts.md#why-network-games-lost-sync).

The launcher's *Multiplayer check* turns the program and the data files that affect the simulation into a short code. Two players can compare their codes to see which files are different. Nothing is sent over the network.

## HD text

The mod hooks the Windows functions that the game uses to draw text (`TextOutA`, `DrawTextA` and `DrawTextExA`). The game still draws its text as usual, but the mod records:

- which pixels the text changed and what was underneath
- the text itself, along with its position, spacing, font and color (from hooks on `ExtTextOutW` and `ExtTextOutA`)

Before showing the frame, the mod restores the background and draws the same text at your screen's resolution on an overlay.

The hard part is knowing when something covers the text, such as the cursor, the fog or a menu. The mod handles this with one rule: it only replaces a piece of text while the game's frame still contains exactly the pixels that were drawn there. Everything else is shown as the game drew it.

Scores, chat and messages are first drawn to small off-screen surfaces and then copied to the screen. The mod tracks those copies too. The same overlay keeps interface text and the tooltip box at their normal size when you zoom the battlefield.

## Audio

`dsound.dll` implements DirectSound buffers on top of a WASAPI mixer.

## Launcher

The launcher is a self-contained .NET 11 app with both DLLs built in. Its window is made with [Avalonia](https://avaloniaui.net/), so the same code runs on Windows and Linux.

The Hotkeys window changes the same files as the game's own Options > Hotkeys screen: `player1.hki`, or `player1.hk2` for Expanding Fronts, with one file per player. The names come from the game's language files.

### Linux

On Linux, the launcher and the game use Wayland, or X11 if there is no Wayland. To use X11 on a Wayland desktop, start the launcher with `WAYLAND_DISPLAY= ./SWGBModern-linux-x64`. The launcher starts the game with Wine.

**Setup.** When you click Play and something is missing, the launcher offers to download it. It shows you the files and where they come from, and nothing is downloaded before you agree. You don't need a terminal or an administrator password.

- **Wine**, if you don't have it or if yours is older than version 11. It comes from [Kron4ek's Wine builds](https://github.com/Kron4ek/Wine-Builds), needs no 32-bit libraries, and goes into `~/.local/share/SWGBModern/wine-program`. Only the launcher uses it.
- **Microsoft's DirectPlay**, for multiplayer. This game can't create a network game with Wine's own version. The file is Microsoft's DirectX package from February 2010. Microsoft no longer offers it, so it comes from the Internet Archive. Winetricks uses the same file.

The launcher only accepts files with the expected checksum. To see what is set up, or to start over with a new Wine folder, use the *Linux* section on the Play tab.

**Details**

- The game uses Wayland with Wine 11 or newer, if Wine includes its Wayland driver. If the game closes before its window opens, the launcher tries again on X11.
- On Wayland, the desktop decides which monitor the game opens on. If you choose a monitor other than the primary one, the game uses X11.
- The game gets a Wine folder of its own, `~/.local/share/SWGBModern/wine`. Your other Wine folders are not touched. Set `WINEPREFIX` or `WINE` to use another folder or another Wine. Otherwise the launcher uses the Wine it has downloaded, and then the one of your system.
- Wine has its own `ddraw` and `dsound`. The launcher makes sure that the ones in the game folder are used.
- The base game looks in the registry for its CD, and asks for one if there is no entry. GOG's installer makes that entry. If it is missing, the mod adds it to the Wine folder, so a copied game folder works too.
- Names and chat are typed into a Windows control on top of the game. On Wayland the game's picture covers it, so the mod draws the line into the picture.
- What Wine prints is saved in `wine.log`, next to the other logs.
- Steam has to start the Steam version. Enter `"/path/to/SWGBModern-linux-x64" %command%` as its launch options and click Play in Steam. The launcher shows this line with the right path and copies it for you.
- To play the intro videos, install FFmpeg with your package manager.
- Network games on Linux have only been tested with two copies on one PC, not between two PCs.
- With an X11 window on a Wayland desktop and a monitor faster than 62 Hz, the mod uses its frame rate limiter instead of VSync. VSync would hold the game at about 60 fps there.

## Game versions

The GOG and Steam versions have the same data and the same game code. The mod treats them the same, apart from this:

| Version | What is different | What the launcher does |
|---|---|---|
| GOG, current | Nothing | Starts the game's own program |
| GOG, from around 2014 | Its `win32.dll`, which plays the music, can stop Windows 10 and 11 while they load Clone Campaigns | Adds a corrected file, `swgbm.dll`, and starts a copy of the program that loads it |
| Steam | The programs are encrypted until they start, and need Steam. Steam's setup makes Windows ask for administrator rights for them. | Starts Steam if needed, then an exact copy of the program with another name. The mod applies its changes once the program has unlocked itself. |

- The copies are named `*.swgbm.exe`, or `*.4gb.exe` with the 4 GB option. *Uninstall* removes them.
- The 4 GB option has no effect on the Steam version, because its copy protection doesn't accept a changed program. You don't lose much: with every enhancement on at 4K, a mission used about 1.3 of the 2 GB that the game has without it. If you own both versions, choose the GOG one to use this option. It works with Expanding Fronts in any case, which brings its own program.
- Start the game from the launcher rather than from Steam. It runs without administrator rights that way. If you want Steam's Play button to open the launcher, enter `"C:\path\to\SWGBModern.exe" %command%` under *Properties > General > Launch options*. The launcher then selects the Steam version.
- If *Run as administrator* is set for the game's own program, the launcher starts a copy without it. The game doesn't need these rights.
- GOG's old version can also start from GOG Galaxy or a shortcut. The launcher adds `battlegrounds_x1.exe.manifest` and the folder `SWGBModern.Music` for this, and Windows then loads the corrected file. If you had tried to start the game before, restart Windows once.

## Safety

- **Game files.** The mod only adds files and never changes the game's own. If another `ddraw.dll` or `dsound.dll` is there, it makes a backup and *Uninstall* restores it.
- **Power loss.** Settings and DLLs are written to a temporary file first and then swapped in, so an interruption can't leave you with a half-written file.
- **Updates.** The launcher only downloads updates from this project's GitHub releases over HTTPS and checks their SHA-256 hash. If a new launcher fails to start, the old one is restored.
- **Renderers.** A renderer that keeps crashing or failing is disabled temporarily. See [Rendering](Rendering.md#when-a-renderer-fails).
- **Crash dumps.** If the game crashes or runs out of memory, the mod saves a dump to `SWGBModern\logs\crash dumps`. It keeps the 10 newest and never uploads them.
- **Testing.** Both DLLs are fuzz tested with AddressSanitizer and UndefinedBehaviorSanitizer, using random API calls in all six renderers. See [Building and testing](Development.md#testing).
