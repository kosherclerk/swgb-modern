# How the mod works

SWGB Modern consists of two DLLs and a launcher. The game loads the DLLs from its own folder in place of the Windows versions:

- `ddraw.dll` handles graphics and input, and patches the engine.
- `dsound.dll` handles sound.

All engine patches are applied **in memory**. The game's files stay as they are. Before the mod patches anything, it compares the original bytes, and it only patches programs that it knows: the base game, Clone Campaigns 1.1 and [Expanding Fronts](ExpandingFronts.md).

This page explains each feature. Some topics have a page of their own:

- [How the original game works](GameEngine.md): what we found out about the engine
- [Rendering](Rendering.md): how a frame gets from the game to your screen
- [Multiplayer](Multiplayer.md): faster orders, lost messages, the same camera for all, and out-of-sync games
- [Color pipeline](ColorPipeline.md): image formats, palettes and drawing functions

**On this page:** [Picture size](#picture-size) · [Smooth motion](#smooth-motion) · [Zoom](#zoom) · [HD text](#hd-text) · [Smooth fog](#smooth-fog) · [Sound and videos](#sound-and-videos) · [Shorter waiting times](#shorter-waiting-times) · [Saved games](#saved-games) · [Mouse and keyboard](#mouse-and-keyboard) · [Launcher](#launcher) · [Linux](#linux) · [Game versions](#game-versions) · [Crash at the start of a match](#crash-at-the-start-of-a-match) · [Safety](#safety)

## Picture size

### Widescreen

Settings: `Widescreen`, `GameWidth`, `GameHeight`

The engine has an interface layout and panel images for [three sizes](GameEngine.md#screens) only. The mod adds yours:

1. It replaces 1280×1024 with your resolution in all places where the engine uses that size.
2. When the engine loads its table with the interface layout, the mod returns a changed copy. The unit buttons stay on the left, the minimap moves to the right, and the info panel between them gets wider.
3. When the engine loads the image of the command panel, the mod returns a wider version of it.
4. The engine would choose a smaller panel image if the screen has fewer than 1024 lines, and one that doesn't exist from 1600×1200 on. The mod makes it use the 1280-pixel image at every widescreen size.

To make the panel image wider without cutting through its decorations, the mod looks for the plainest path from top to bottom and repeats the pixels along it. It finds the path with dynamic programming, by comparing the colors of neighboring pixels.

The technology tree gets similar treatment. Its rows are spaced for the height of your screen. Up to 1023 lines, the artwork is stretched to fit. Above that, the mod makes it longer by repeating the empty lines around the big numbers. Up to version 2.1.6, it stretched the artwork up to 1200 lines, and at 1080 lines the numbers [covered the text below them](GameEngine.md#the-technology-tree).

Nothing is written to the game's data files.

### Size of the game

In the launcher: *Size of the game* on the Display tab

This works like the display scale in Windows. At 100%, one pixel of the game is one pixel on your screen. That shows the most of the map, but everything is small on a 4K monitor. At 200%, everything is twice as large and you see a quarter as much of the map.

The launcher divides your monitor's resolution by the percentage to get the game's resolution. It recommends the size whose height is closest to 1024 lines, the largest size of the original game. The panel then takes up about the same part of the screen as it did in 2001.

### Units on the map

In the launcher: *Units on the map* on the Display tab

On a 4K monitor you may want large buttons and text, but still see a lot of the map. *Smaller, to see more of the map* does that. The game draws a battlefield that is larger than your screen, and the mod shows it zoomed out so that each game pixel gets one screen pixel. The panel is drawn separately and keeps its larger size.

### Automatic filter

Setting: `Filter=auto`

The best way to enlarge the picture depends on the factor. At exactly 2x or 3x, every game pixel becomes a square of the same size, and the Nearest filter is perfect. At 1.5x, Nearest would make some pixels larger than others. The Sharp filter hides that by blending the edges. The automatic filter looks at the current factor in every frame and picks one of the two, so it also changes while you zoom.

## Smooth motion

### 60 fps

Setting: `GameFPS`

[Three limits](GameEngine.md#frame-rate) keep the original at 10 to 20 pictures per second. The mod raises all three to match your monitor. Units move by the time that has passed, so the game speed stays the same.

At 60, 75 or 144 Hz, every picture shows something new. Above 100 pictures per second, units only move in every second picture, because moving them more often costs time and makes no visible difference.

### Scrolling

Setting: `SmoothScroll`

The original camera jumps by half a tile at a time. The mod moves it by the same whole number of pixels in every frame. If the distance depended on the exact time between two frames, the picture would shake, because that time changes by a millisecond now and then.

The position is a multiple of 2 pixels, so that the fog's checkerboard still fits together. With smooth fog, there is no pattern, and steps of 1 pixel are possible.

The mod also fixes the vertical jumps on slopes.

**Pictures that take longer.** In a large battle, the game sometimes needs more time for a picture than the screen shows one. It [moves the camera before it calculates the battle](GameEngine.md#scrolling). So the late picture moved one step, and the next one two: the map jerked. The mod now moves the camera right before the picture is drawn. It works out how many times the screen will have changed its picture by then, and moves the map by as many steps.

We measured this while scrolling in a saved battle with many units, in Expanding Fronts at 60 Hz. The step of a picture should fit the time since the picture before. The difference was 7.7 ms on average, and is now 4.2 ms. In 25% of the pictures it was more than 12 ms, now in 9%. The pictures don't come more often than before: only their position is right.

In network games with short turns, this stays as it was, see below.

If you hold two opposite arrow keys, the map follows the key you pressed last. In the original, [left and up always win](GameEngine.md#scrolling), so the map seemed to get stuck when you changed direction quickly. This also works with your own shortcuts for scrolling, and in the technology tree with Left and Right.

Shortcuts for scrolling can also use Ctrl, Alt or Shift, for example Ctrl+Right. In the original, [the game crashes](GameEngine.md#scrolling) at the start of every battle with such a shortcut. This fix is always on, also if the mod only changes the picture.

In multiplayer games with short turns, the game [doesn't wait for the screen](Multiplayer.md#shorter-turns), so it runs several times for each picture. The mod then counts the pictures that really reach the screen and moves the map once for each of them.

All of this also works in Expanding Fronts, which [needs a few extra changes](ExpandingFronts.md#how-swgb-modern-behaves-under-ef).

## Zoom

Setting: section `[Zoom]`

The engine has no zoom. The mod lets the game draw a picture that is large enough for the furthest zoom-out, and then shows a part of it. The battlefield and the panel are drawn separately, so the panel keeps its size.

**Saving time.** Drawing the large picture takes longer. While the zoom is changing, the game draws all of it. About 1.5 seconds after it stops, the mod makes the game's map view as small as the part you can see.

**Menus.** They keep their normal size while the battlefield stays zoomed. [See below](#menus-over-the-battlefield).

**Full-screen pages.** Save Game and the scenario editor would fill the entire large picture, with tiny text or with buttons outside of the visible part. The mod gives these pages the size of your screen instead (`0x4B7970`) and shows only that part of the picture.

**A fixed view of the map.** The setting `Camera=1366x768` shows as much of the map as a screen of this size. The mod multiplies the width by the height without the panel (250 rows, or 200 at the smallest sizes) and gets a number of map pixels. It then finds the zoom at which your battlefield shows that many. This zoom becomes the starting point and the furthest zoom-out. The scenario editor is left out, because there you need to see as much as possible.

**Expanding Fronts.** If its own resolution patch is on, the mod can't make the picture larger. You can then zoom in, but not out.

### Menus over the battlefield

The game draws its menus and dialogs into the same picture as the battlefield, so they would be zoomed too. The mod separates them (`src/ddraw/dialoglayer.cpp`):

1. Before the game draws the window, the mod saves the battlefield at that place. Before the game draws the battlefield the next time, it puts the saved part back. So both pictures stay complete.
2. The battlefield is shown with your zoom, and the window on top of it at its normal size.
3. The windows have round corners and an empty border. To find them, the mod lets the game draw each new window twice, over two different colors. Where the color shows through, the window is empty, and you see the battlefield.
4. The mouse pointer is part of the same picture. The mod finds it by comparing the picture before and after the game draws it, and shows it on top of everything.
5. Mouse positions inside the window are converted without the zoom.

Up to version 2.1.6.1, the zoom went to 100% while a menu was open. In multiplayer games with a limited view, black areas then hid the rest of the map. Neither is needed anymore. The short line for chat messages has no layer of its own. It is shown with the battlefield's texts, and the scenario editor still uses 100%.

**In multiplayer, the battlefield keeps moving** behind a menu and while you are in another program. [The original stops drawing there](GameEngine.md#drawing-behind-a-menu). The mod changes the two places where the game asks if the battlefield is active, and lets it draw in the background. This only changes what is drawn. The simulation isn't touched. Single-player games stop while a menu is open, so nothing changes for them.

## HD text

Setting: `HDText`

The game draws its text at its own low resolution. The mod replaces it with the same text at the resolution of your screen:

1. The mod hooks the Windows functions that draw text. The game still draws as usual.
2. For each text, the mod records which pixels changed, what was there before, and the text itself with its position, font and color.
3. Before the frame is shown, the mod puts the old pixels back, so the game's text disappears.
4. It draws the same text in high resolution on a transparent layer above the picture.

**When something covers the text.** The cursor, a menu or the fog can cover a text. The mod has one simple rule: it replaces a text only while the game's picture still contains exactly the pixels that were drawn for it. If something else is there, the mod shows what the game drew.

**Copied text.** The game draws scores, chat and messages into small images first and then copies them to the screen. The mod follows these copies.

**Many messages at once.** Expanding Fronts draws each message as five texts: four black outlines and the text itself. All five are copied to the battlefield again in every frame. If something moves behind a message, the mod has to find out which pixels of the old texts are still there.

Up to version 2.1.5, it did this separately for every pair of old and new texts. With eight messages on the screen, that took almost half of the game's time, and the frame rate dropped from 60 to about 44. The scores and the clock on the battlefield are drawn in the same way, so they cost time for as long as they were shown. The mod now checks the five texts of a line together, once per frame. This takes about a fifth of the time.

**Texts while scrolling.** The sharp texts are a separate picture on top of the game's picture. Up to version 2.1.5, the mod drew this whole picture again whenever the list of texts changed, and even a different order counted as a change. While you scroll, the game draws its messages in every frame, but the texts in the bottom panel less often, so the order kept changing. At 3840x2160, drawing the texts and sending them to the graphics card took about 8.5 ms per frame. The frame was then too late for the screen, and the game had to wait for the next one. With scores and messages on the screen, scrolling dropped to about 40 fps, although the processor was only half busy.

The text picture is now divided into strips of 32 rows. The mod calculates a number for each strip from the texts in it, and draws only the strips whose number has changed. It also keeps the finished images of the last 128 texts, because scrolling moves the old texts away and the same ones are drawn again.

**Leftover pieces of texts.** The game saves the picture under the cursor in a small image and puts it back later. If only the edge of a text is under the cursor, the mod gets a small piece of that text, sometimes with a single black pixel of its outline.

Up to version 2.1.5, the mod could mistake other black pixels for such a piece. This happened most often on the bottom panel, because the panel is mostly black. The mod then found the piece again wherever the cursor went, and its list of texts kept growing. In one Expanding Fronts battle, the list had about 4,700 entries after 45 minutes, and 2,800 of them counted as visible, although there was almost no text on the screen. The mod compares each visible text with all the others, so this took more and more time. The frame rate dropped from 60 to about 20, although the processor and the graphics card still had time left. Restarting the game helped, because the list was empty again.

A piece of a text now needs at least 12 pixels of its letters to count. Smaller pieces are dropped. There is one exception: a small piece that isn't black counts as long as its letters and the pixels right next to them haven't changed. Short texts that are complete, such as a single period, aren't affected.

**Pieces of names in the technology tree.** When the tree scrolls, a name at the edge can leave the picture. Up to version 2.1.5, the mod kept such a name in its list and checked later whether it was still there. By then, another card was at that place. All names have the same color, and the cards have the same distance from each other. So some strokes of the new name could be at exactly the same pixels as strokes of the old one. The mod could then take the old name for still being there and show pieces of it over the new one. We only saw this in a test program that scrolls a similar tree, not in the game itself.

Now, when a part of the picture is moved over a text, that text is removed from the list, or the covered part of it.

**Names cut at the edge.** While the tree scrolls, a name at the edge can be drawn in two parts. The mod draws each part at the size of your screen. Up to version 2.1.5, the position of each part was rounded on its own. If the picture isn't enlarged by a whole number, for example from 1920 to 2560 pixels, the two parts could be one screen pixel apart. The mod now rounds the place where the whole name starts, so all of its parts fit together.

**White dots at the end of a name.** Up to version 2.1.6, a few bright dots could stay next to a name in Expanding Fronts' technology tree while it scrolled, for one picture. In our test, this happened in about 1 of 900 pictures.

When a card comes in at the left edge, the end of its name appears first, often just two or three pixels. The game then moves the picture, [redraws one column more than necessary](GameEngine.md#the-technology-tree) and draws the whole name over its old end. The mod saw changed pixels right next to such a small piece and dropped it. The remaining pixels then counted as the picture behind the new name, so the mod left them on the screen.

If only the first or last column of a text has changed and everything else is exactly as it was drawn, the rest of the text now counts. In about 4,800 pictures, the dots didn't appear again.

The same layer keeps text at its normal size when you zoom.

## Smooth fog

Settings: `SmoothFog`, `FogBrightness`

The original covers areas that you have explored but can't see at the moment with a black checkerboard. The mod wraps the engine's function that draws images (`0x651BC0`). For an image in the fog, it draws all pixels and then replaces each color with a darker one from the palette. The table for this is calculated once per palette.

The result is still an ordinary 8-bit picture. That's why scrolling, zoom and all renderers work with it without changes. [Color pipeline](ColorPipeline.md#smooth-fog) has more details.

## Sound and videos

**Sound engine.** Setting: section `[Audio]`. `dsound.dll` replaces DirectSound. It converts all sounds to the sample rate of your audio device in high quality, mixes them and sends them to Windows through WASAPI. If many sounds play at once, a limiter prevents distortion. The sound follows your default device when you change it.

**Volume.** Setting: `IsolateVolume`. The game's sliders control the Windows mixer. The mod gives the game a mixer of its own, so the sliders change only the game.

**Intro videos.** Setting: `PlayIntro`. They use an old codec (Indeo 5) that Windows may not have. The launcher can convert them with FFmpeg. The mod plays them inside the game window.

## Shorter waiting times

| Setting | What the original does | What the mod does |
|---|---|---|
| `IdleCPU` | Uses 100% of a CPU core while it waits | Puts the game to sleep until there is something to do |
| `FastBattleStart` | Plays a tune for 6–9 seconds before a battle starts | Starts the battle right away |
| `FastNetworkCheck` | Freezes for 2–3 seconds when you return to the menu, because it tests all network types | Skips the slow test. Real connections are not affected. |
| always on | Measures the processor's speed for 5 seconds at the first start | Uses the speed that Windows reports |
| always on | Fades the colors of a screen that is already empty | Skips the fade |

Up to version 2.1.6, the last one was missing in Expanding Fronts. Leaving a battle now stops the game for 0.40 instead of 0.65 seconds there, and a battle starts about 0.7 seconds sooner.

## Large battles

Setting: `LargeBattles`

In [very large battles](GameEngine.md#large-battles), the game needs most of a processor core. The mod replaces a few slow calculations with faster ones:

| Calculation | Original | Mod |
|---|---|---|
| Kinds of ground a unit may stand on (251 kinds in Expanding Fronts) | About 400 ns | About 50 ns |
| Distances while finding a way, for each tile | About 18 ns | About 6 ns |
| [Cliffs between a unit and its target](GameEngine.md#large-battles) | About 800 ns | About 300 ns, less on open ground, and nothing if the same question comes again in the same moment |
| Enemies in reach of a computer player's unit, for each enemy | About 13 ns | About 8 ns |
| Things in a unit's way, for each thing | About 14 ns | About 9 ns |
| Outline around obstacles | About 690 ns | About 460 ns |
| Finding a group of units by its number, with up to 5,000 groups | About 6,500 cycles | About 800 cycles |
| Changing 128 colors | About 570,000 cycles | About 2,900 cycles |
| Three places where the processor waits for its own memory write | Waits | Doesn't wait |

The results are exactly the same as in the original, so network games stay in sync with players who don't have the mod. A test compares millions of results with the original code. In real battles, 3.8 million answers about the ground and 6.3 million about cliffs were also compared, and none was different.

The first and second change lower the load only a little, by 1 to 4 percentage points in the battles we measured.

The changes for cliffs and enemies matter most. Computer players choose the targets of all their units at once, about twice per second. In a battle with 7 computer players at Hardest, a frame with these calculations took 60 to 80 ms instead of 17 ms, so the game stuttered. In about 80 seconds of this battle, there were 80 such frames before the change and 2 after it. The average rose from 51 to 55 fps.

After version 2.1.6, we measured two saved battles of this kind again, for about 2,450 frames each. 99% of the frames took less than 27 ms, and none took more than 33 ms. The rest of the work is spread over many small parts of the engine. The largest single place needs about 1% of the time of the game's thread.

**On slower PCs.** These changes matter more there, because a slow processor has no time to spare. We played the same saved battle in two copies of Expanding Fronts, one with all these changes and one with only the first few (ground, distances, waits, and a slower check for cliffs). Both could use only a limited share of one processor core:

| Share of a core | View | Before | After |
|---|---|---|---|
| 100% | Shield generators | 52 fps | 59 fps |
| 80% | Shield generators | 40–45 fps | 55–56 fps |
| 60% | Shield generators | 30–33 fps | 38–42 fps |
| 60% | Empty sea | 40 fps | 43 fps |

With the full core and time to spare, the processor time for a frame fell from about 48 to 40 million cycles with shields in view, and from 41 to 37 million elsewhere. The slowest 1% of the frames fell from about 170 to 80–90 million cycles. A slow processor also has less fast memory, which this test can't imitate. The numbers from a real slow PC will be different.

HD text got faster too. For each text, the mod checks which parts are still on the screen. If the picture under a text changes all the time, this check now takes about a third of the time. The result is the same for every pixel, which another test compares.

We also tried calculating the world less often when a battle gets too slow. The load went down, but units moved less smoothly and fewer new pictures reached the screen. The mod therefore doesn't do this on its own. In Expanding Fronts, [you can choose it yourself](ExpandingFronts.md#low-frame-rate-in-large-battles).

## Saved games

**Autosave.** Settings: `AutoSaveMinutes`, `AutoSaveFiles`. The engine has an [unused autosave](GameEngine.md#saved-games-and-hotkeys). The mod turns it on for single-player games and decides when it runs. It counts only the time you actually play, replaces the oldest file, and doesn't run while you watch a recorded game.

**Backups.** Setting: `SaveBackups`. Before the game overwrites a saved game, the mod copies the old one to `SWGBModern\save backups`. You can restore it with *Restore a saved game...* on the Fixes tab. Autosaves and recorded games are not backed up.

## Mouse and keyboard

**Mouse position.** The game thinks that it runs at its own resolution at the top left of the screen. The mod hooks the Windows functions for the window and the mouse and converts all coordinates.

**Switching to another program.** Setting: `PauseOnFocusLoss`. When you leave a battle, the mod presses F10 for you, so the menu is open when you come back. Up to version 2.1.6, the battle went on behind that menu, because [the game ends its own pause](GameEngine.md#switching-to-another-program) when you return. The mod now removes the game's note about this pause, so the battle waits until you close the menu. If you had paused the game yourself, it stays paused after that. Network games don't pause.

**The focus at the start.** Windows can refuse the game the focus when it starts, for example if you click in another window while it loads. The mod then sends an empty mouse input, which moves nothing. Windows gives the focus to the program with the last input, so the game may take it. Up to version 2.1.6, the mod shared the input of the other window instead (`AttachThreadInput`). The game was in front then, but Alt+Tab skipped it: you couldn't get back to the game with these keys. This is now only the last resort.

**Mouse lock.** Setting: `LockCursor`. The mouse stays inside the picture, in battles and in menus, so you can scroll at the edge when you have several monitors and don't leave the game by accident. It is free as soon as another program is in front, for example after Alt+Tab or the Windows key. Up to version 2.1.6.1, it was also free in menus and when the game was paused.

**Keys.** The mod returns only the [two defined bits](GameEngine.md#text-and-input) of each key's state. This stops the map from scrolling by itself.

**Text boxes.** The fields for names and chat are Windows text boxes. The mod moves them to the right place and makes their font fit the enlarged picture.

## Launcher

The launcher is a .NET 11 program that contains both DLLs and doesn't need an installation. Its window is made with [Avalonia](https://avaloniaui.net/), so the same code runs on Windows and Linux.

- **Installing.** When you click Play, it copies the DLLs and the settings to the game folder if they are missing or old.
- **Mods.** Each mod gets a full copy of the game. See [Mods](../README.md#mods).
- **Hotkeys.** The Hotkeys window changes the same [file](GameEngine.md#saved-games-and-hotkeys) as the game's own Options > Hotkeys screen. The names of the commands come from the game's language files.
- **Multiplayer check.** It calculates a checksum of the program and of all data files that affect the rules. Nothing is sent over the network.
- **4 GB option.** A 32-bit program can normally use 2 GB of memory. The launcher makes a copy of the program with a flag that raises the limit to 4 GB, and starts the copy.

## Linux

The launcher runs directly on Linux and starts the game with Wine. [The game on Linux](Linux.md) explains the setup. This is what happens in the background:

**Wine**

- The launcher uses the `wine` command of your system, or the one that the variable `WINE` points to.
- It doesn't check the version. Instead, it runs a small 32-bit program once to see whether this Wine can run the game.
- If Wine is missing, the launcher installs it with the package manager of your distribution, through `pkexec`. Your system asks for the password, and the launcher never sees it. The launcher doesn't contain Wine and doesn't download it from anywhere else.
- Some distributions build Wine without support for 32-bit programs and offer it as a separate package. On Debian and Ubuntu, the launcher finds out by looking at the packages that `wine64` recommends.
- The game has its own Wine folder, `~/.local/share/SWGBModern/wine`. Your other Wine folders are not touched. Set `WINEPREFIX` to use a different one. The launcher only adds what the game needs to such a folder. It never replaces, moves or resets it.
- Wine has its own `ddraw` and `dsound`. The launcher tells Wine to use the ones in the game folder.
- Messages from Wine are saved in `wine.log`, next to the other logs.

**Wayland and X11**

- The launcher uses Wayland if it is available, and X11 otherwise. To use X11 on a Wayland desktop, start it with `WAYLAND_DISPLAY= ./SWGBModern-linux-x64`.
- The game uses Wayland with Wine 11 or newer, if that Wine has a Wayland driver. If the game closes before its window opens, the launcher tries again with X11.
- On Wayland, the desktop decides on which monitor the game opens. If you choose a monitor other than the primary one, the game uses X11.
- If the game runs on X11 on a Wayland desktop with a monitor faster than 62 Hz, the mod uses its own frame rate limiter. VSync would limit the game to about 60 fps there.
- On Wayland, the mod's picture covers the game's text boxes for names and chat. The mod draws the typed text into the picture instead.
- On Wayland, Wine 11 doesn't tell a game that you switched to another program, so the battle went on. The mod now watches two other messages from Wine. When you leave, Wine clears the text of your input method (`WM_IME_NOTIFY` with `10h`). When you come back, it reports your keyboard layout (`WM_INPUTLANGCHANGEREQUEST`). The mod then tells the game what Wine doesn't. This works on a real Linux PC (KDE Plasma, Wine 11.23) with Alt+Tab and the Windows key, in Clone Campaigns and Expanding Fronts. If you hold Alt for a moment, Wine reports for an instant that you are back when you let go of it, and right after that that you left again. The mod therefore also accepts such a report in the open game menu, for half a second after you come back. This last part is only tested on Windows so far, with the same messages.
- On Wayland, Wine doesn't know on which monitor the game is. With two monitors of different speeds, the mod could take the wrong refresh rate, for example 75 pictures per second on a 60 Hz monitor. In this case, the mod now measures it: two seconds after the start, it shows 60 pictures without a pause and checks how long that takes. On a real Linux PC, it measured 60.0 on a 60 Hz monitor and 74.8 on a 75 Hz one. Until then, for about three seconds after the start, the game uses the rate that Wine gives.

**Multiplayer and the CD check**

- Wine's own DirectPlay can't create a match in this game. The launcher runs `winetricks directplay`, which installs Microsoft's version.
- The base game looks for its CD in the registry. GOG's installer creates that entry. If it is missing, for example because you copied the game folder, the mod adds it to the Wine folder.

## Game versions

The GOG and Steam versions have the same data and the same game code. They differ in how they start:

| Version | What is different | What the launcher does |
|---|---|---|
| GOG, current | Nothing | Starts the game's own program |
| GOG, from around 2014 | The file `win32.dll` plays the music. On Windows 10 and 11, it can stop Clone Campaigns from starting. | Adds a corrected file, `swgbm.dll`, and starts a copy of the program that loads it |
| Steam | The programs are encrypted and need Steam. Steam's setup makes Windows ask for administrator rights. | Starts Steam if needed, and then an exact copy of the program with a different name. The mod waits until the program has decrypted itself. |

**Start the game from the launcher, not from Steam or GOG Galaxy.** The copies above are only used that way.

- The copies are called `*.swgbm.exe`, or `*.4gb.exe` with the 4 GB option. *Uninstall...* removes them.
- **Steam's Play button** can open the launcher. In Steam, enter `"C:\path\to\SWGBModern.exe" %command%` under *Properties > General > Launch options*. The launcher then selects the Steam version.
- **Administrator rights** are not needed. If *Run as administrator* is set for the game's program, the launcher starts a copy without it.
- **GOG's old version** also works from GOG Galaxy or a shortcut after the launcher has set it up. For this, it adds `battlegrounds_x1.exe.manifest` and the folder `SWGBModern.Music`, which make Windows load the corrected file. If you had tried to start the game before, restart Windows once.
- **The 4 GB option doesn't work with the Steam version**, because its copy protection doesn't accept a changed program. In our test at 4K with all enhancements, a mission used about 1.3 of the 2 GB that are available without the option, so you don't lose much. It does work with Expanding Fronts, which has its own program.

## Crash at the start of a match

The original game can crash [when it shuffles the players](GameEngine.md#the-crash-at-the-start-of-a-match), about once in 1,600 starts. The cause is one single random number, the highest one.

Since version 2.1.5, the mod fixes this in the base game, Clone Campaigns and Expanding Fronts. For the two calculations of the shuffle, it replaces the highest random number, 32767, with 32766. All other numbers stay the same, so teams and civilizations are the same as without the mod. The simulation of the battle isn't changed.

## Safety

- **Game files.** The mod only adds files. If there is already another `ddraw.dll` or `dsound.dll`, the launcher makes a backup, and *Uninstall...* restores it. If you installed several of them over time, it keeps them all in `SWGBModern\backup` and restores the last one.
- **Power loss.** Settings and DLLs are written to a temporary file first and then swapped in. An interruption can't leave a half-written file. If another program, such as a virus scanner, is using the file at that moment, the launcher tries again for about a second.
- **Updates.** The launcher downloads updates only from this project's GitHub releases, over HTTPS, and checks their SHA-256 hash. GitHub's API answers only 60 requests per hour from one network, so the launcher asks GitHub's normal web pages for the newest version first. It uses the API only for the details of a newer version. If the API refuses, the launcher takes the notes from the release feed and the checksum from the file `SHA256SUMS` of that release. The old launcher is renamed to `SWGBModern.exe.old` and only deleted once the new one has started.
- **Version numbers.** The launcher compares all four numbers of a version: 2.1.5 is followed by the hotfix 2.1.5.1, and that by 2.1.6. A test build like 2.1.5-test.3 counts as older than 2.1.5. Launchers up to 2.1.4 compare only three numbers, so they don't offer a hotfix of their own version, such as 2.1.4.1.
- **Renderers.** If a renderer keeps crashing or failing, the mod stops using it for a while. See [Rendering](Rendering.md#when-a-renderer-fails).
- **Crash dumps.** The mod is ready for a crash as soon as Windows loads it, before the game's own code runs. (Up to version 2.1.5, this began only when the game started to use DirectDraw, so an earlier crash left no dump.) If the game crashes or runs out of memory, the mod saves a dump to `SWGBModern\logs\crash dumps`. It keeps the 10 newest and never uploads them.
- **Testing.** Both DLLs are tested with random calls in all six renderers, with tools that find memory errors (AddressSanitizer and UndefinedBehaviorSanitizer). See [Building and testing](Development.md#testing).
