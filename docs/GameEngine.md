# How the original game works

Star Wars: Galactic Battlegrounds came out in 2001 and uses the Genie engine, the same engine as Age of Empires II. Its source code isn't public. Everything on this page was found by disassembling the game, watching it run and measuring it.

This page describes the game without the mod. To see what the mod does with this knowledge, read [How the mod works](HowItWorks.md).

> Numbers like `0x4FDAF1` are memory addresses in the Clone Campaigns 1.1 program, unless the text says otherwise. The program is always loaded at the same place in memory, so the addresses are the same on every PC. The base game has the same code at other addresses.

**On this page:** [Programs and files](#programs-and-files) · [Screens](#screens) · [Drawing](#drawing) · [Time and speed](#time-and-speed) · [Text and input](#text-and-input) · [Sound](#sound) · [Saved games and hotkeys](#saved-games-and-hotkeys) · [Multiplayer](#multiplayer) · [Data in memory](#data-in-memory) · [Known bugs](#known-bugs)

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

### One thread

The game's program does everything on one thread. It never creates another one itself and has no locks (neither function is among its imports). Its functions for files and memory, such as `0x6330B1` (opens a file) and `0x6340C7` (reads from it), are only safe on this thread.

So never call the engine from another thread. One of our tests did, and made Expanding Fronts read a text file while the game opened a speech. In 1 of about 12 runs, the game crashed at `0x547003` with a division by zero. That is the place where the MP3 player (`0x546E40`) divides by a number from the file's header. That the two files got mixed up is our conclusion from the code. We didn't watch it happen.

### What the game leaves open

We played the same campaign mission six times in one session and counted what was still open in the main menu. The number of windows and drawing objects stayed the same. Memory grew by about 1 MB per battle. The number of open handles grew by 12 to 16 per battle. None of those we could trace come from the mod:

- 10 searches in the `Campaign` folder and 1 in `Data\Load`, in Clone Campaigns. The game starts a file search at `0x635005`, but it doesn't contain the function that ends one.
- The mission's briefing file, such as `Campaign\Media\xc2s1_beg.mm`
- One or two finished threads of `WIN32.dll`, which plays the CD music in GOG's versions. In Expanding Fronts, one or two events per battle are added. They most likely come from this file too, because it creates both, but we didn't trace them.

Expanding Fronts also searches the `Campaign` and `SaveGame` folders this way. All of this is harmless, because Windows allows about 16 million handles per program. The mod leaves it as it is.

## Screens

The menus always run at 800×600. When a battle starts, the game switches to the resolution chosen in its options. The original has three: 800×600, 1024×768 and 1280×1024.

Every screen and dialog has a name inside the engine, such as `Main Menu`, `Game Screen` or `Objective Dialog`. The engine remembers which screen is open and which dialog is on top of it.

### Drawing behind a menu

A screen consists of panels: the battlefield, the minimap, the buttons and so on. A menu or dialog in a battle is one more panel, and it is drawn last. All of them are drawn into one picture.

| Place | Meaning |
|---|---|
| `0x6ADBB8` | The list of screens. `+10h` is the current screen, `+1Ch` the window on top of it. |
| Panel `+0Ch` | Position and size |
| Panel `+1Ch` | Name |
| Panel `+38h` | What must be redrawn: 0 is nothing, 2 is everything |
| Panel `+58h` | List of the panels inside this one |
| `0x4F7E60` (base game `0x4F6A70`) | Draws the battle screen |
| `0x4B6A00` (base game `0x4B64B0`) | Draws all other panels |

**While a menu or dialog is open, the original only draws that window.** It asks whether the battlefield is active (`0x4B7440`) in two places: before drawing (`0x4F7EC5`, base game `0x4F6AD5`) and at the end of each step, when it would ask for a new picture (`0x4F8DA1`, base game `0x4F79B1`). Only the line for chat messages and the help window are exceptions.

In a single-player game you don't notice this, because the battle is paused. In a multiplayer game, the battle continues behind the menu, and only the picture stands still. The steps, the turns and the messages to the other players go on as usual, so this has no effect on the speed or on the sync of the match.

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

**How it scrolls.** The game moves the picture that is already there and draws only the new cards at the edge. The names are part of that picture, so they aren't drawn again. At 1920×1080, a card is 63 pixels wide and the next one starts after 67 pixels. All names have the same color and font.

**The text below the numbers.** The engine writes "1st Tech Level" at a fixed distance below the middle of the row: 25 pixels at 769 to 1200 lines, 33 pixels at all others (`0x46CD5C` in Clone Campaigns). The distance doesn't grow with the height of the row. If the artwork is stretched, the big number reaches down into this text.

In Expanding Fronts, the strip that is drawn after scrolling is one column of pixels wider than the distance the picture was moved. A name that begins in this strip is drawn as a whole, also over its own end, which was already there. We saw this in our recordings of the game's drawing, not in its code.

## Drawing

The CPU draws everything into an 8-bit image, in which each pixel is a number from 0 to 255. A palette says which color each number stands for. [Color pipeline](ColorPipeline.md) describes the image formats, the palettes and the drawing functions.

**Only changes are redrawn.** The battlefield keeps two lists, one with the objects in the current picture and one with those in the last picture. It compares them and redraws only the areas that changed. When the camera moves, the engine shifts the existing picture and draws only the new strips at the edges.

**An object can disappear at the lower edge.** A bird flies high above the ground, so it can be visible while the ground below it is outside the picture. When the whole picture is drawn again, for example after a menu was open, the bird can be missing, although it was there before. We saw this at the lower edge at 2744x1436, in the base game and in Clone Campaigns. It didn't happen in the few tries at the original's sizes, and we don't know the exact cause. When it draws, the engine goes through 24 more half rows of tiles than fit into the picture (`0x60DBE0`, only read from the code). So a lack of rows is probably not the reason. Later we put birds at 54 places around the lower edge in Clone Campaigns and drew the picture again each time: none of them disappeared. It is rare and harmless.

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

In single player, Expanding Fronts goes further. In our test, pressing plus on the number pad twice changed the speed from Normal to 3.0, and pressing it twice more changed it to 5.0. The clock on the battlefield (F11) shows the current speed. The speed is stored in the saved game and is used again when you load it.

### Large battles

A battle gets slower because the game has more to calculate, not because it has been running for a long time. We let eight computer players at Hardest fight each other in Expanding Fronts for 55 minutes on the game's clock, at speed 3.0. The game needed 20% of a processor core at the start and about 90% at the end. Memory use grew from 420 to 490 MB.

Restarting the original game doesn't help by itself: the same battle, loaded from its autosave into a fresh game, needed the same time. In another large battle at Normal speed, the game itself needed about 70% of a core, and the mod's extras (HD text, smooth fog and zoom) about 7% more. The engine calculates everything on one processor core, so more cores don't help. A higher game speed makes it worse, because more has to be calculated per second.

If a restart does help, the cause isn't the size of the battle. The mod itself had [such a bug](HowItWorks.md#hd-text) up to version 2.1.5.

**Where the time goes.** In two battles of this size, calculating the world took about half of the time of the game's thread, and drawing about a quarter. The rest was mostly waiting. No single part dominates, so there is no single place to fix. The largest parts were these:

| Address | What it does | Share of the thread |
|---|---|---|
| `0x4BD6A0` | Finds a way for a unit, tile by tile. For each of the 8 tiles around one, it calculates three distances (`0x4BDE75`). | About 10% |
| `0x651BC0` | Draws sprites | 3–7% |
| `0x4B0CA0` | Collects the kinds of ground a unit may stand on. It checks a list with one number for each kind: 32 kinds in Clone Campaigns, 251 in Expanding Fronts. | Up to 6% in Expanding Fronts before the mod's change |
| `0x61F110` | Updates what each player sees | 1–3% |

**Long frames.** The average hides the worst part. In an Expanding Fronts battle with 7 computer players at Hardest, about one frame per second took 60 to 80 ms. A frame should take less than 17 ms. In the long frames, 41% of the time went into choosing targets for the computer players' units (`0x592670`), compared with 8% in the other frames.

For each possible target, the game asks whether the attacker has an advantage. The function at `0x55BBC0` returns a factor. We only read these values from the code and didn't measure any damage:

- 1.25 if the attacker stands higher or if there is a cliff on the way that faces the right direction (`0x55DA10`)
- 0.75 if the attacker stands lower
- 1.0 otherwise

To find a cliff, `0x55DA10` walks from the attacker to the target in steps of half a tile. For each new tile, it calls `0x55D8D0` for that tile and its two neighbors. That function searches the things on the tile for one of class `0x16`, which is a cliff, and compares the direction of the line with the cliff's (byte `+0x45`, table at `0x6924E8`). The game asked this about 67,000 times per second in our battle. Expanding Fronts uses the same code. The base game doesn't have it in this form.

**Shield generators.** We compared the same battle with several shields in view and with an empty part of the map in view. With the shields and buildings, a frame needed about a quarter more processor time. On a fast PC, that was only 1 to 2 fps, because there was time to spare. On a slow PC, it is much more. The extra time went into these parts:

- Drawing the sprites (`0x651BC0`, `0x647D60` and `0x6481B0`) and the outlines of units behind buildings (`0x6531E0`). This time is spread over many instructions, so there is no single slow place.
- The mod's own check whether a hint on the battlefield is still there. The picture under the hint changes all the time, so the check ran several times per frame. [It's now about three times as fast](HowItWorks.md#large-battles).
- Changing colors, see the next paragraph.

**Colors that change.** The function at `0x472390` changes colors of the palette. It also updates nine tables of shades (at `0x7A1338`, 256 bytes each) if `0x7A1C78` isn't 0. The loop at `0x4724AF` writes each of these values 256 times to the same place. Neither the value nor the place changes in the loop, so 255 of the 256 writes do nothing. A change of 128 colors takes about 570,000 processor cycles this way, and 2,900 if each value is written once. The code is the same in Galactic Battlegrounds, Clone Campaigns and Expanding Fronts, in the GOG versions we compared.

**Lists that the engine searches.** Several parts of the engine walk through a whole list to find one thing. With thousands of units, nearly every step waits for memory:

| Address | What it does |
|---|---|
| `0x591580` | Collects the enemies in reach of a computer player's unit. It goes through all units that the player knows (computer player `+348h` is their number, `+34Ch` the list with 44 bytes for each), and calls `0x551C60`, `0x623DB0` and `0x4C0410` for each one. |
| `0x4B22B0` | Checks the things on the map in a square, to find what is in a unit's way. `0x415DD0` is an exact copy of this function. |
| `0x4A76E0` | Calculates the outline around some points, corner by corner. The way finder uses it to go around obstacles. |
| `0x624610` | Finds a group of units by its number (`+8`) in the list at map `+0x1B4`. |
| `0x4989F0` | Adds a tile to the way finder's list of open tiles, sorted by cost. `0x4988D0` calls it for the tiles around one. On average it took 13 steps to find the place, and 97 at most. The mod leaves this as it is: comparing the costs with newer processor instructions gives the same order, but in a test outside the game it saved only 2 to 4 of about 30 ns per tile. |

The list of groups grows more than you would expect. In a battle with 7 computer players, it held about 4,000 groups, and the game had made 1.1 million of them since the start. `0x624640` makes a group and gives it the next number (map `+0x1EC`). `0x6246F0` and `0x624760` remove one. The number of groups is at map `+0x1E8`. `0x4BCA50` reads a group from a saved game, with its old number.

The cliffs on a tile are in the tile's list of things. `0x496B60` adds a thing to it, and `0x496A60` and `0x496970` remove one.

**Rounding.** The game sets the processor to calculate with 64 bits of precision (`0x61EE1F` and `0x61F9CF`, control word `0x37F`). Only the game's main thread does this. Windows programs normally use 53 bits. This matters for anyone who replaces a calculation: the last bit of a result can be different, and then network games no longer match.

Some of the places in the first table write one byte and read four bytes from the same address right after it (`0x61F22D`, `0x61F31A` and `0x4BE526`). The processor has to wait for the write each time. [The mod makes some of these calculations faster](HowItWorks.md#large-battles).

**How often the world is calculated.** The check at `0x61E92A` skips the calculation until enough time has passed: 50 ms in the original, and 16 ms with 60 fps. Units move by the time that has passed, so this doesn't change the game speed. It changes the load a lot. In Expanding Fronts, we compared 16 ms with 32 ms:

| Battle | Load at 16 ms | Load at 32 ms |
|---|---|---|
| Large battle, Normal speed | 76% | 50% |
| Very large battle, speed 3.0 | 81% | 58% |
| The same battle, speed 5.0 | 90% | 70% |

With 32 ms, units move about 30 times per second instead of 60. We measured this in single player only. A recorded game uses the times stored in the recording.

### Scrolling

The engine turns the time since the last step into a distance and rounds it down to half a tile. That is a jump of 48 pixels about every 50 ms, at any frame rate. On slopes, the whole picture also jumps up or down by 24 pixels, because the engine takes the camera's height from the tile in the middle of the screen.

**Two opposite arrow keys.** The routine for the arrow keys (`0x5FD480` in Clone Campaigns, `0x5F97A0` in the base game) asks for *left* before *right* and for *up* before *down*, and takes the first one that is held down. If both are down, *left* and *up* always win. Players notice this when they change direction quickly and press the new key before they release the old one: from right to left, the map turns at once. From left to right, it goes on to the left until the old key is up.

The keys aren't fixed. The engine looks them up in its table of shortcuts, group 2 (`0x486B20`, the table is at `+0x12AC` in the game object). Commands 0 to 3 are left, right, up and down. Commands 4 to 7 are the same for a second set of keys.

**Shortcuts with Ctrl, Alt or Shift crash the game here.** For these, `0x486B20` adds `40000000h`, `20000000h` or `10000000h` to the key. The routine for the arrow keys then takes the whole number as the place in its list of 256 keys (`0x5FD4FA` and seven more places), which is far outside the list. The routine for the mouse wheel does it right and uses only the lowest byte (`0x4F91CB`). We tried it with Ctrl+Right in both programs: the game crashed as soon as a battle started.

The technology tree has the same order, *left* before *right* (`0x464A99` in Clone Campaigns, `0x464069` in the base game). It always uses the Left and Right keys, not the table of shortcuts. We tried it: with both keys down, the tree went on to the left until its end.

**Scrolling comes before the calculation.** For each picture, the game does three things in this order:

1. It moves the camera. The main loop's function calls the screen's idle function (`0x5EF5BB` calls `0x429330` in Clone Campaigns, `0x5EB85B` calls `0x428A80` in the base game). In the map view this is `0x616960`, entry `+58h` of its function table. It calls one routine for the mouse at the edge (`0x616B60`) and one for the keys (entry `+148h`).
2. It calculates the next step of the world (`0x5EFAD7` calls `0x4F8290`; `0x5EBD77` calls `0x4F6EA0`).
3. It draws the picture, at the end of the same function (`0x4F8E45`, `0x4F7A55`).

In a large battle, step 2 can take longer than the screen shows one picture. The camera was moved before that, so the late picture shows a position that is already old. The next picture then has to make up for it with a step twice as long. Players see this as a jerk while scrolling. The time of the last step is in the map view, `+D40h` for the mouse and `+D5Ch` for the keys. `+D44h` and `+D60h` say whether it is scrolling.

### Waiting

The engine has several places where it waits longer than it needs to:

| When | What happens | How long |
|---|---|---|
| Always | While there is nothing to do, the game keeps asking Windows for new messages without a pause. This uses 100% of one CPU core. | Constantly |
| First start on a PC | It measures the speed of the processor to choose the level of detail. | 5 s |
| Clicking *Start Game* | It plays the music of your civilization and only then starts the battle. The screen stands still. | 6–9 s |
| Returning to the menu | It tries every type of network connection to see which ones work. | 2–3 s |
| Changing screens | It fades the colors in a loop (`0x42DDA0`) and does nothing else in that time. Leaving a mission has four of these fades. Expanding Fronts doesn't change this. | 130 ms each |

### Switching to another program

The game learns from Windows that it is in front or not (`WM_ACTIVATEAPP`, handled at `0x429BE0` in Clone Campaigns and `0x429330` in the base game). While it is in the background, its main loop (`0x425E60`) only waits for messages. A Windows timer still gives it one step about every 60 ms (16 per second, `0x428E80`).

**It doesn't draw anything then.** Several places prevent it, one after the other (Clone Campaigns):

| Address | What it checks |
|---|---|
| `0x428AD5` (base game `0x428225`) | `WM_PAINT`: does one of the game's windows have the keyboard (`GetFocus`)? |
| `0x428402` | The start of the paint routine: is the field `+30h` set? If not, it only shows the old picture again. |
| `0x4F7E8D`, `0x4B6A2A` | The battle screen and all other panels check `+30h` once more. |

When the game loses the focus, it also gives up the surfaces of its mouse pointer (`0x49EB00`).

**The game pauses by itself.** If a single-player battle is running and the player switches away, the game pauses it. When the player comes back, it goes on. These fields belong to the game object (its address is at `0x6A3684` in Clone Campaigns):

| Field | Meaning |
|---|---|
| `+30h` | 1 while the game is in front |
| `+1DCh` | What the game is doing. It only pauses by itself with the values 4, 6 and 7. |
| `+B3Ch` | 1 if the game paused by itself. Coming back, it clears this field and ends the pause. |
| `+B40h` | 1 if the battle was already paused before a menu opened. If it is 0, the battle goes on when the menu closes (`0x45E98D`). |

**A flaw in this:** when the player comes back, the game doesn't check whether a menu has been opened in the meantime. The battle then runs behind the open menu. In the original this can hardly happen, but [the mod opens the menu](HowItWorks.md#mouse-and-keyboard) when you switch away.

**During loading**, nothing has to be paused. The clock of the battle is still at 0, and a mission shows its objectives first.

## Text and input

**Text.** The game uses Windows' own functions (GDI) to draw all interface text into its 8-bit picture. The text has the resolution of the game and gets blocky when the picture is enlarged.

**Messages on the battlefield.** Each line has a small image of its own (620x20 pixels in Expanding Fronts at 1920x1080). The game draws the text there and copies the image to the battlefield in every frame, with a transparent background. We have never seen more than eight lines at a time.

**Computer players write a lot when they develop fast.** Every new tech level is announced, and they also send taunts. The cheat `forcebuild` applies to them as well. With seven computer players, all eight lines were filled right after it was typed.

**The order of drawing changes.** Messages, scores and the clock are drawn again in every frame while the view scrolls. The texts of the bottom panel are only drawn when the panel is. Code that remembers texts in the order they were drawn sees a new order in many frames, although nothing on the screen has changed.

**Typing.** The fields for names and chat are normal Windows text boxes placed on top of the game window.

**The mouse pointer at the start of a screen.** The engine moves the pointer to the middle of its window or picture (`0x49FB70`). With the mod's zoom, the picture is larger than the screen, so this point can lie outside. The mod then uses the middle of the screen. Otherwise, the mouse lock would hold the pointer at the edge, and the map of the scenario editor would scroll by itself.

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

### Starting a match

When the match begins, the game replaces everything that was left to chance in the room (`0x519BF0`). The room has 8 places, and for each place the game remembers a team and a civilization:

1. **It shuffles the places.** It swaps two random places, ten times. This decides in which order the players get a random team. This step had [a bug that crashed the game](#the-crash-at-the-start-of-a-match).
2. **Random teams.** Team number 6 means "random". With fewer than 4 players, a random team becomes "no team". Otherwise, the game first makes sure that there are two teams, and then puts each player in the smallest team.
3. **Random civilizations.** Civilization number 30 means "random". The game picks one and tries up to 100 times to find one that isn't taken yet. If everyone chose "random", all players should get different ones. If somebody chose a civilization, only players of the same team should.

Steps 2 and 3 are read from the program's code. We have only tested the shuffle.

### Turns

The game is divided into short **turns**. An order that you give in one turn is carried out two turns later on all PCs. This leaves time for the order to reach everyone. If the orders of one player are missing, everyone waits.

The player who created the game is the **host**. Every PC knows the host's number: it is at `+200Ch` in the network object and arrives with the list of players (`0x434802`). If the host leaves, another player takes over and the number changes (`0x4379D9`, only read from the code). The host's PC decides how long a turn is and tells the others. It calculates two numbers (`0x447FC0`):

- the length of a step, between 30 and 150 ms
- the number of steps in a turn, at least enough for 250 ms

The shortest possible turn is 9 steps of 30 ms, or 270 ms, no matter how fast the connection is. An order therefore takes between 270 and 540 ms, even on a local network.

Every match also starts with turns of 900 ms. The host looks at the connection for the first time after 18 turns, and then shortens the turns gradually. For about the first 16 seconds, everything moves in jerks.

**A new length doesn't take effect right away.** The host sends it to all players together with the turn in which it begins, which is two turns later. Each PC remembers only **one** upcoming change. If another one arrives before the first has begun, the game ignores the second one without an error (`0x4479A0`). In the original this doesn't normally happen, because there are always many long turns between two changes. If it does happen, the PCs continue with different turn lengths and go [out of sync](#out-of-sync).

A turn contains one step more than its length suggests. With 9 steps, this makes multiplayer games run 11% faster than the speed setting says.

### Messages

The game uses DirectPlay, an old part of DirectX. It sends messages without a guarantee that they arrive, so the engine does that work itself:

1. Every message has a number.
2. The receiver confirms each message with a small message of its own (`0x438C10`).
3. If a confirmation doesn't come, the sender repeats the message after the usual time plus half a second (`0x438DD0`).
4. If the receiver notices a gap in the numbers, it asks for the missing message (`0x439450`). It only notices the gap when a later message arrives.

Step 4 rarely helps. When a message is lost, everyone waits for it, so nobody sends a later one. One lost message therefore stops the game for all players for more than half a second.

A receiver ignores messages it already has (`0x435359`) and keeps messages that arrive too early (`0x438A00`).

### Finding a game

The game doesn't answer searches for its room itself. Windows starts a small helper for this, `dplaysvr.exe`. It listens on port 47624 and answers for all rooms on the PC.

**When the helper ends.** It counts the games that have opened a room on this PC. When the last of them has closed, it ends itself.

**A room that nobody can find.** The helper doesn't check whether another game is opening a room at that very moment. If one is, that game still gets the answer that everything is fine, but the helper is gone right after. The room is open, and nobody can find it. The helper doesn't come back by itself. If the host closes the room and opens it again, others can find it.

This can only happen when two games run on the **same PC**, because each PC has its own helper. Players with one game per PC don't run into it, so the mod doesn't change anything here. We saw it once in 32 matches of our tests, which run several games on one PC. We then held the helper at this point on purpose, and the same thing happened.

For developers, in the 32-bit files of Windows 11 (`10.0.26100.4202`): the helper counts at `0x4053E4` and ends itself at `0x4017CD`, without its lock. A game signs up at `0x5DF06D09` in `dpwsockx.dll`. The tests [sign themselves up too](Development.md#network-games), so the count never reaches 0 while they run.

### Joining a game

1. The player who joins opens the connection (`0x43CB60`). The game shows its loading screen.
2. The game of the host adds the new player (`0x436F8A` to `0x43744A`) and sends the list of all players to everyone (`0x435EE0`).
3. When the new player's game finds itself in this list (`0x43448C`), it opens the room.

**The original has no time limit.** The main menu notes that it waits (`+A1Ch`) and since when (`+A20h`). Both are set at `0x51228F` in Clone Campaigns and `0x510BEF` in the base game, but we found no code that uses the time. If the host's game ends or hangs after step 1, the other player stays on the loading screen until they press Esc. The list is sent without a guarantee, so a lost list should have the same effect. We saw the first case in Expanding Fronts, where [a bug causes it](ExpandingFronts.md#crash-when-somebody-joins). The second case and the addresses are only read from the code. [The mod adds a limit](Multiplayer.md#joining-a-game).

**How the game ends it.** Esc is handled at `0x4296A9`. If the host turns a player away, the game sends itself the message `WM_USER` with `0x17B4`. The main menu handles it at `0x51280C`: it leaves the match, goes back to the menu and shows "Unable to join game."

**DirectPlay has a limit of its own.** Step 1 can fail with the message "Unable to join game." We saw this once, on a test PC that was very busy: DirectPlay gave up after about 5 seconds. Joining again worked.

Joining through another program is different: there, the game gives up after 30 seconds (`0x5EF33F`). This is also only read from the code.

**Errors of DirectPlay.** The game passes the result of its DirectPlay calls to one function, together with a name such as "Join MP Game" (`0x4305D0`, in the base game `0x42FD30`). The original only writes it to a log that is turned off. The mod adds errors to [its own log](Troubleshooting.md#what-the-log-tells-you), except for three that are part of normal operation: no message waiting (`887700BE`), a buffer that is too small (`8877001E`), and a call that isn't finished yet (`8000000A`).

### Out of sync

Every 40 turns, each PC sends checksums of its own world (`0x4496A0`). The engine compares them. If they differ, it ends the match without saying what was different.

The checksums round the position of every unit to whole tiles. A difference can therefore exist for a long time before the game notices it.

### When a player leaves or switches away

- **Opening a menu:** the match continues at the same speed. Only [the picture of that player stands still](#drawing-behind-a-menu).
- **Switching to another program:** the game of that player only takes about 16 steps per second (`0x428E80`). That can be too slow for the turns, and then everyone waits. The worlds stay the same. Expanding Fronts changes the main loop (`0x425EA6`, `0x425EC1`), so that it never waits during a battle, but it keeps the question before that, whether the game is in front (`0x425E9B`). So it has the same problem, and its short turns make it worse.
- **A PC that disappears:** if a player's game crashes or loses its connection, the others have to wait. In a test in which the host's game was ended suddenly, the match continued after about 72 seconds.

## Data in memory

The mod and its tests read these places. The mod's [faster calculations](HowItWorks.md#large-battles) use the ones for the map, the tiles and the unit types, and their results are the same as the engine's. All of them are for Clone Campaigns, and Expanding Fronts uses the same ones. In the base game, the pointer to the game is at `0x6A0FD4`, and the rest is the same.

| Where | What |
|---|---|
| `0x6A3684` | Pointer to the **game** |
| Game `+1B4h` | Pointer to the **network** part |
| Game `+420h` | Pointer to the **world** of the current battle. It is empty in the menus. |
| Game `+9B7h` | Number of places in the room |
| Game `+9C4h` | The team of each place, one byte each. 6 is random. |
| Game `+13F4h` | The civilization of each place, one byte each. 30 is random. |
| World `+10h` | Time of the battle. It stands still while the game is paused. |
| World `+28h` | 1 while the battle is paused, one byte |
| World `+48h`, `+4Ch` | Number of players, and the list of players. The first one owns the animals and plants. |
| World `+ACh`, `+B4h` | List of all things on the map by their number, and how many there are. Things with a negative number are in a second list at `+B8h`, `+C0h`. |
| Player `+78h` | The player's units: `+4` is the list, `+8` is their number |
| Player `+178h`, `+17Ch` | Position of the player's camera on the map |
| Unit `+10h`, `+14h` | The unit's number, and the pointer to its type |
| Unit `+3Ch`, `+58h` | Hit points, and the state. The engine only counts a unit as alive if it has at least 1 hit point and a state of 2 or less. |
| Unit `+48h`, `+4Ch`, `+50h` | Position on the map and height above it. Birds fly at a height of 9. |
| Unit type `+3Ch`, `+40h`, `+144h` | Size in both directions, and the range (read by `0x446090`) |
| Map `+08h`, `+0Ch`, `+BF18h` | Width and height in tiles, and the list of rows. Each tile takes 32 bytes. |
| Tile `+0Dh`, `+14h` | Number of things on the tile, and the list of them |
| Map `+1B4h`, `+1E8h`, `+1ECh` | The groups of units: the list, how many there are, and the number for the next one |
| `0x6AD988` to `0x6AD994` | The area of the move or shot that is being checked: right, left, bottom, top. Used by `0x4B22B0`. |
| Network `+10C8h` | The current turn |
| Network `+2040h` + 4 × player | The last turn for which this player's orders have arrived |
| Network `+15FCh` | Pointer to the turn lengths. There, `+140h` is the turn at which the next length begins, or 0. |

## Known bugs

These are bugs in the original programs. The mod fixes or avoids all of them.

| Bug | Cause |
|---|---|
| The game can crash when a match starts, about once in 1,600 starts | It writes past the end of a list, see [below](#the-crash-at-the-start-of-a-match) |
| Matches with Gungans can be out of sync from the first second | [Gungan ground is placed too early](Multiplayer.md#gungans) |
| The map scrolls by itself | Undefined bits in the state of a key, see [Text and input](#text-and-input) |
| Shadows can get dark spots | When only part of a picture is redrawn, the engine can draw part of a shadow twice. A shadow darkens what is below it, so that part gets too dark. |
| The interface doesn't fit at other resolutions | The layout, the panel and the technology tree only support three sizes, see [Screens](#screens) |
| Wrong colors after Alt+Tab | Windows and other programs can change the 256-color palette while the game is in the background |

### The crash at the start of a match

[When a match starts](#starting-a-match), the game shuffles the 8 places of the room. It keeps them in a list with the entries 0 to 7 and picks an entry with this calculation:

```
entry = 8 × random number ÷ 32767
```

The random number is between 0 and 32767. For all numbers except the highest, the result is 0 to 7. For 32767 it is 8, and there is no entry 8. The memory behind the list holds the address at which the program has to continue after the shuffle. The game swaps this address with the number of a place, and then jumps to address 0 to 7, where there is no program.

- **How often:** each start uses 20 random numbers, so it happens about once in 1,600 starts.
- **How it looks:** the game closes at the waiting screen, right before the battle. The error is `c0000005` at an address from `00000000` to `00000007`.
- **Where:** `0x519E91` and `0x519EBB` in Clone Campaigns and Expanding Fronts, `0x518651` and `0x51867B` in the base game.

The game calculates random choices this way in 115 places in Clone Campaigns. We looked for those that use the result as a position in a list, by reading the code:

| Where | What it does | Can it go wrong? |
|---|---|---|
| `0x519E91`, `0x519EBB` | Shuffles the places of the room | Yes, this is the crash above |
| `0x4DE00D`, `0x4DE02E`, `0x4E6B51`, `0x4E6B70` | Picks a random tile of the map | No, it multiplies by the size minus 1 |
| `0x6236A8`, `0x6236D1` (base game `0x61F938`, `0x61F961`) | Gives the players of a scenario random places | It would leave one player without units, but the game never uses it: both calls that start a scenario (`0x61E393`, `0x61E640`) turn this option off |

The search followed the result for 40 instructions, and not into other functions. So it can have missed a place.

[How the mod fixes it](HowItWorks.md#crash-at-the-start-of-a-match)

### Expanding Fronts

Expanding Fronts has a bug of its own that can cause out-of-sync games. See [Why network games lost sync](ExpandingFronts.md#why-network-games-lost-sync).

### Watching computer players

In the settings of a single-player battle, your own place can also be given to a computer player: click the arrow next to your name and choose "Computer". You then watch the battle from that player's side. This is how we test long battles.

"Allow Spectators" in the additional options is something else. According to the texts in EF's `efpatch.dll`, it starts a separate program that sends the match to a server on the internet, so that other people can watch. We haven't used it.

EF also records every battle to `SaveGame/autoreplay.mg2`, even when "Record Game" is turned off. After 55 minutes with eight computer players, the file was 10 MB.
