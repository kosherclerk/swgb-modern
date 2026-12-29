# How the original game works

Star Wars: Galactic Battlegrounds came out in 2001 and uses the Genie engine, the same engine as Age of Empires II. Its source code isn't public. Everything on this page was found by disassembling the game, watching it run and measuring it.

This page describes the game without the mod. To see what the mod does with this knowledge, read [How the mod works](HowItWorks.md).

> Numbers like `0x4FDAF1` are memory addresses in the Clone Campaigns 1.1 program, unless the text says otherwise. The program is always loaded at the same place in memory, so the addresses are the same on every PC. The base game has the same code at other addresses.

**On this page:** [Programs and files](#programs-and-files) · [Screens](#screens) · [Drawing](#drawing) · [Time and speed](#time-and-speed) · [Text and input](#text-and-input) · [Sound](#sound) · [Saved games and hotkeys](#saved-games-and-hotkeys) · [Multiplayer](#multiplayer) · [Known bugs](#known-bugs)

## Programs and files

There are three programs built from almost the same code:

| Program | Game | Hotkey file |
|---|---|---|
| `Battlegrounds.exe` | The base game | `player1.hki` |
| `battlegrounds_x1.exe` | Clone Campaigns | `player1.hki` |
| `battlegrounds_x2.exe` | [Expanding Fronts](ExpandingFronts.md), a community mod based on the Clone Campaigns program | `player1.hk2` |

The GOG and Steam versions contain the same game code. They differ in how they start and how they play music. See [Game versions](HowItWorks.md#game-versions).

The game's data is in the `Data` folder:

| File | Contents |
|---|---|
| `interfac.drs`, `graphics.drs`, `terrain.drs` | Archives with the images for the interface, the units and buildings, and the ground. Clone Campaigns adds its own archives, which end in `_x1`. |
| `genie*.dat` | The rules: every unit, building and technology with its values |
| `*.dat`, `*.col` | Tables for shading, shadows, fog and terrain blending. See [Color pipeline](ColorPipeline.md). |

Every resource in a `.drs` archive has a number. The game loads all of them through a single function that takes the type and the number. That makes it easy to replace a resource: a mod only has to change what this one function returns.

## Screens

The menus always run at 800×600. When a battle starts, the game switches to the resolution chosen in its options. The original has three: 800×600, 1024×768 and 1280×1024.

Every screen and dialog has a name inside the engine, such as `Main Menu`, `Game Screen` or `Objective Dialog`. The engine remembers which screen is open and which dialog is on top of it.

### Interface layout

The positions of the interface elements in a battle come from a text table called "Resolution Specific Rects" (resource 53290). It has one column for each of the three resolutions. The game compares its width with 800, 1024 and 1280 to pick a column, so it has no layout for any other size.

### The bottom panel

The command panel is one large image. The game chooses it by comparing both the width and the height of the screen (`0x4FDAF1`):

| Screen is at least | Panel image |
|---|---|
| 1600×1200 | Number 51150 plus the civilization's art set. The original game doesn't contain these images. |
| 1280×1024 | Number 51140 plus the civilization. These are 1280×250 pixels. |
| 1024×768 | A smaller image, 200 pixels high |
| anything else | The 800×600 image |

Widescreen sizes such as 1366×768 and 1600×900 have fewer than 1024 lines, so they get one of the smaller images. These are too narrow for the screen.

### The technology tree

The technology tree has artwork and row spacing for 600, 768 and 1024 lines. At any other height, the engine can combine the artwork of one size with the spacing of another. The rows then no longer line up with the tech levels, and the last row can end up below the edge of the screen.

## Drawing

The CPU draws everything into an 8-bit image, in which each pixel is a number from 0 to 255. A palette says which color each number stands for. [Color pipeline](ColorPipeline.md) describes the image formats, the palettes and the drawing functions.

**Only changes are redrawn.** The battlefield keeps two lists, one with the objects in the current picture and one with those in the last picture. It compares them and redraws only the areas that changed. When the camera moves, the engine shifts the existing picture and draws only the new strips at the edges.

**The comparison often fails.** Some bytes in these lists are never set, so they contain whatever was in memory before. If they differ, the engine considers every object changed and redraws all of them in every picture. This often happens from the second mission on.

**Fog of war** is a checkerboard: every second pixel is black. The pattern is fixed to the screen, not to the map. This is why the camera can only move in steps that keep the pattern aligned. The original uses steps of 8 pixels.

## Time and speed

### Frame rate

Three separate limits keep the game at a low frame rate:

| What | Limit | Address |
|---|---|---|
| Units move and animations advance | Every 50 ms (20 per second) | `0x61E92A` |
| The battlefield is redrawn | Every 100 ms (10 per second) | `0x4F2FD7` |
| The minimap is redrawn | Every 333 ms (3 per second) | `0x4F2F17` |

A Windows timer that fires every 50 ms drives all of this (`0x4251C5`).

In single player, units move by the time that has passed, not by a fixed distance per frame. More frames therefore make the game smoother but not faster.

### Game speed

The speed setting is a factor on real time: Slow is 1.0, Normal is 1.5 and Fast is 2.0. At Normal, the clock in the game runs 1.5 times as fast as a real clock.

### Scrolling

The engine turns the time since the last step into a distance and rounds it down to half a tile. That is a jump of 48 pixels about every 50 ms, at any frame rate. On slopes, the whole picture also jumps up or down by 24 pixels, because the engine takes the camera's height from the tile in the middle of the screen.

### Waiting

The engine has several places where it waits longer than it needs to:

| When | What happens | How long |
|---|---|---|
| Always | While there is nothing to do, the game keeps asking Windows for new messages without a pause. This uses 100% of one CPU core. | Constantly |
| First start on a PC | It measures the speed of the processor to choose the level of detail. | 5 s |
| Clicking *Start Game* | It plays the music of your civilization and only then starts the battle. The screen stands still. | 6–9 s |
| Returning to the menu | It tries every type of network connection to see which ones work. | 2–3 s |
| Changing screens | It fades the colors in a loop and does nothing else in that time. Leaving a mission has four of these fades. | 130 ms each |

## Text and input

**Text.** The game uses Windows' own functions (GDI) to draw all interface text into its 8-bit picture. The text has the resolution of the game and gets blocky when the picture is enlarged.

**Typing.** The fields for names and chat are normal Windows text boxes placed on top of the game window.

**Keys.** The engine reads the state of all keys from Windows. Only two bits of each state have a defined meaning: "held down" and "switched on" (for keys like Caps Lock). The engine treats every value above 1 as "held down". If any other bit is set, the map scrolls although nobody is pressing a key.

## Sound

Sound effects go through DirectSound. Music comes from the CD, or from files if it is the GOG or Steam version.

The volume sliders in the game's options don't change the volume of the game. They change the mixer of Windows. On a modern version of Windows, that affects the volume of the whole system.

## Saved games and hotkeys

**Saved games** have a different file extension in each program: `ga1` in the base game, `gax` in Clone Campaigns and `ga2` in Expanding Fronts.

**Autosave.** The engine has an autosave that the game never offers. It can only be turned on from the command line (`AUTOSAVE=seconds`). It creates a new file every time, never deletes old ones, and also runs in multiplayer, where the short pause affects the other players.

**Hotkeys.** The hotkey file is compressed with Deflate. Inside are a version number (1.0), the number of groups, and for each group the number of hotkeys followed by 12 bytes for each. There is one file per player.

## Multiplayer

### Every PC runs the whole game

The PCs don't send each other the positions of units. They only send **orders**, such as "these units move there". Every PC then calculates the entire battle by itself. This method is called *lockstep*. It needs very little data, but it only works if every PC calculates exactly the same result.

Even the random numbers must be the same. The whole program shares one random number generator. If one PC draws a single extra random number during the simulation, the worlds become different.

### Turns

The game is divided into short **turns**. An order that you give in one turn is carried out two turns later on all PCs. This leaves time for the order to reach everyone. If the orders of one player are missing, everyone waits.

The player who created the game is the **host**. The host's PC decides how long a turn is and tells the others. It calculates two numbers (`0x447FC0`):

- the length of a step, between 30 and 150 ms
- the number of steps in a turn, at least enough for 250 ms

The shortest possible turn is 9 steps of 30 ms, or 270 ms, no matter how fast the connection is. An order therefore takes between 270 and 540 ms, even on a local network.

Every match also starts with turns of 900 ms. The host looks at the connection for the first time after 18 turns, and then shortens the turns gradually. For about the first 16 seconds, everything moves in jerks.

A turn contains one step more than its length suggests. With 9 steps, this makes multiplayer games run 11% faster than the speed setting says.

### Messages

The game uses DirectPlay, an old part of DirectX. It sends messages without a guarantee that they arrive, so the engine does that work itself:

1. Every message has a number.
2. The receiver confirms each message with a small message of its own (`0x438C10`).
3. If a confirmation doesn't come, the sender repeats the message after the usual time plus half a second (`0x438DD0`).
4. If the receiver notices a gap in the numbers, it asks for the missing message (`0x439450`). It only notices the gap when a later message arrives.

Step 4 rarely helps. When a message is lost, everyone waits for it, so nobody sends a later one. One lost message therefore stops the game for all players for more than half a second.

A receiver ignores messages it already has (`0x435359`) and keeps messages that arrive too early (`0x438A00`).

### Out of sync

Every 40 turns, each PC sends checksums of its own world (`0x4496A0`). The engine compares them. If they differ, it ends the match without saying what was different.

The checksums round the position of every unit to whole tiles. A difference can therefore exist for a long time before the game notices it.

### When a player leaves or switches away

- **Switching to another program:** the game of that player only takes one step every 50 ms (`0x428E80`). That can be too slow for the turns, and then everyone waits.
- **A PC that disappears:** if a player's game crashes or loses its connection, the others have to wait. In a test in which the host's game was ended suddenly, the match continued after about 72 seconds.

## Known bugs

These are bugs in the original programs. The mod fixes or avoids all of them.

| Bug | Cause |
|---|---|
| The game can crash when a match starts, about once in 1,600 starts | The game shuffles the 8 players for random teams. If the random number is 32767, the highest one, it writes past the end of its list and overwrites the address it has to return to. |
| Matches with Gungans can be out of sync from the first second | [Gungan ground is placed too early](Multiplayer.md#gungans) |
| The map scrolls by itself | Undefined bits in the state of a key, see [Text and input](#text-and-input) |
| Shadows can get dark spots | When only part of a picture is redrawn, the engine can draw part of a shadow twice. A shadow darkens what is below it, so that part gets too dark. |
| The interface doesn't fit at other resolutions | The layout, the panel and the technology tree only support three sizes, see [Screens](#screens) |
| Wrong colors after Alt+Tab | Windows and other programs can change the 256-color palette while the game is in the background |

Expanding Fronts has a bug of its own that can cause out-of-sync games. See [Why network games lost sync](ExpandingFronts.md#why-network-games-lost-sync).
