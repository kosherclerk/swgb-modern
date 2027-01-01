# Expanding Fronts

Expanding Fronts (EF) is a community mod for Clone Campaigns with its own content and engine changes. SWGB Modern works alongside it. EF stays in charge of its engine changes, while SWGB Modern handles graphics, sound and input. Smooth fog works in EF, and so does zooming in. Widescreen and zooming out also work if you turn off EF's own resolution patch.

The information on this page is based on EF 1.5.5.

## Setup

The easiest way is through the launcher:

1. Extract the EF package.
2. On the **Mods** tab, click *Add a mod...* and select the extracted folder.

This gives EF its own copy of the game. Installing EF over your original game would replace two of its files, `win32.dll` and `MUSIC\Track02.ogg`.

You can also set it up manually by copying `ddraw.dll`, `dsound.dll` and `SWGBModern.ini` next to `battlegrounds_x2.exe`.

## Widescreen and zoom

EF's resolution patch and SWGB Modern's widescreen change the same parts of the game, so only one of them can be active. EF's setting decides which one:

| *Resolution patch* in EF's Configurator | Result |
|---|---|
| Off | SWGB Modern sets the resolution. Widescreen, zoom and the full-height technology tree work as they do in Clone Campaigns. |
| On (EF's default) | EF sets the resolution and uses its own redrawn panel. You can zoom in, but not out past 100%. |

If EF sets the resolution, the launcher asks once what you want when you click Play. To switch later, click *EF settings...* on the Play tab and choose *Widescreen and zoom at 60 fps*. The frame rate always comes from EF's own 60 FPS option. Scrolling is smooth with and without it.

**How much of the map you see.** In EF, a player with a larger monitor sees more of the map. In SWGB Modern, you can choose [how much you see](Settings.md#how-much-of-the-map-you-see), and give all players in your multiplayer games [the same view](Settings.md#the-same-camera-for-all-players). This works with both settings above.

## Playing EF as it is

If you want EF without our improvements, choose *Only the picture* on the Play tab. SWGB Modern then only draws the picture on your screen. Text, sound, resolution and frame rate all come from EF.

If the launcher had changed EF's settings before, it restores them. The only exception is Window Mode, which stays off because it would close the game.

This choice only applies to EF. Clone Campaigns can keep all improvements.

## Compatible settings

The launcher checks EF's settings before each launch and offers to fix any conflicts. To see the options at any time, click *EF settings...* on the Play tab. You can also restore your previous settings there.

| EF setting | With SWGB Modern |
|---|---|
| Window Mode | **Must be off.** It hooks DirectDraw a second time, which makes the game close on startup. If you start the game without the launcher, the mod warns you and offers to turn it off. |
| Alternative Text Rendering | Works, but disables HD text. Use one or the other. |
| Resolution patch, 60 FPS, Large Text, Alternative Chat Box, fog patterns, Delink System Volume, Keydown Object Hotkeys | Work fine. Each was tested individually with HD text on. |

## What you gain

Measured on a 4K monitor at 150% scaling with an RX 9070 XT:

| | Original Clone Campaigns | EF 1.5.5 | Clone Campaigns + SWGB Modern | EF + SWGB Modern |
|---|---|---|---|---|
| Display | Switches the monitor to 800×600 | Switches the monitor's resolution | Borderless 4K, integer scaling | Same |
| Game resolution | Up to 1280×1024 | Widescreen (1366×768 in this test) | 1920×1080 | 1920×1080, or EF's own widescreen |
| CPU in menus | About 100% of one core | About 80% of one core | About 3% | About 3% |
| Renderer | 8-bit DirectDraw | DirectDraw, or GDI in windowed mode | Direct3D 10.1/11/12, OpenGL, Vulkan or software | Same |
| Volume sliders | Change the Windows volume | Optional "Delink" setting | Only change the game | Only change the game* |
| Refresh rate | World 20 fps, view 10 Hz, minimap 3 Hz | 60 FPS option | World 60 fps, view 60 Hz, minimap 10 Hz | EF's 60 FPS option |

\* `efpatch.dll` loads after our DLL and may install its own volume hooks. The last one installed wins, but neither changes the system volume.

SWGB Modern also fixes several problems from EF's own troubleshooting guide:

- red and green pixels caused by palette corruption
- flickering text boxes in fullscreen
- lines in the fog of war caused by fractional scaling
- stuttering caused by GDI text on DirectDraw surfaces
- blurry or cropped images on displays with DPI scaling
- the need for compatibility modes
- "Cannot initialize graphics system" errors

## Low frame rate in large battles

If a long battle with many computer players gets slow, open EF's settings (*EF settings...* on the launcher's Play tab) and turn off "Enable 60 FPS". EF then calculates the world every 32 ms instead of every 16 ms. In our tests, this lowered the load from 76–90% of a processor core to 50–70%. The game speed stays the same, but units move about 30 times per second instead of 60, and only 36–42 new pictures per second reached the screen.

You need to restart the game after changing this. You can save the battle first and load it again. A lower game speed also helps. We tested this in single player only.

## What EF does on first launch

The first time you open EF or its Configurator, it shows "Preparing game files..." for about 10 seconds. A before-and-after comparison of every file in a fresh copy showed the following:

- EF reads the `interfac`, `graphics` and `terrain` `.drs` files and their `_x1` versions, and writes converted copies such as `interfac_p1.drs` next to them. These take up about 300 MB and contain the same images in EF's palette. **The original files and executables are not changed.**
- It then writes `5` to `Data\palette` to mark the conversion as done, and never checks the copies again. If one is missing or empty later, EF stops with "Could not initialize graphics system" or "Cannot load SLP ... from DRS". This happens with any DirectDraw wrapper. To fix it, delete `Data\palette` and EF will convert the files again.
- After that, the Configurator only changes the registry and its log. *Restore Default Settings* takes effect immediately, and *Cancel* doesn't undo it.

## Technical notes

### How EF is built

| File | Description |
|---|---|
| `battlegrounds_x2.exe` | The Clone Campaigns 1.1 executable (same 2002-05-30 link timestamp) with about 100 bytes changed, renamed data paths (`*_x2.drs`, `genie_x2.dat`, registry key "Expanding Fronts") and a new `.patch` section that loads `efpatch.dll` on startup |
| `efpatch.dll` | Applies EF's engine changes in memory: resolution, 60 FPS, DirectWrite text, keydown hotkeys, fog patterns, large maps, editor unlocks and crash fixes. Its settings are in `HKCU\…\Expanding Fronts\Configurator`. Built in 2025 with the MSVC 2015+ runtime. |
| `configurator.exe` | A 3 KB stub that opens the settings dialog in `efpatch.dll`. Hold Shift while starting it to choose between Clone Campaigns and EF. |
| `wndmode.dll`, `wndmode.ini` | Third-party DirectDraw hook used by the "Window Mode" option |
| `widescrn_x2.drs` | Widescreen interface art. EF uses it to create `wide.drs` and `wide_p1.drs` for the selected resolution on every launch. |
| `crashrpt.dll`, `sendrpt.exe`, `dbghelp.dll` | CrashRpt / Doctor Dump crash reporter |
| `*_x2.drs`, `genie_x2.dat`, AI, campaigns | EF's own content. SWGB Modern doesn't use any of it. |

### How SWGB Modern behaves under EF

- It detects EF by the `.patch` section, so a renamed `battlegrounds_x1.exe` (the GameRanger setup) also works.
- It applies its graphics, audio, input, DPI and volume features, and smooth fog. It reads the engine's screen and pause state for the mouse lock and the Alt+Tab menu, but never changes it.
- If `Resolution Patch Enabled` is 0 in EF's registry settings, it also applies widescreen, the full zoom and the technology tree fix. A comparison of EF's program in memory with Clone Campaigns showed that EF leaves all of those places unchanged in that case. With the setting on, it changes most of them.
- It never changes EF's frame rate or game speed. It does keep multiplayer games running at full speed [while a player is in another program](Multiplayer.md#menus-and-other-programs), which EF alone doesn't do.
- It makes scrolling smooth. EF's 60 FPS option doesn't do that: the map still jumps by 48 pixels, about 20 times per second. EF also rounds the position of the camera to quarters of a tile, and sometimes moves it to the middle of a tile. While `SmoothScroll` is on, the mod skips both, as the camera needs its exact position.
- EF marks its window thread as DPI-unaware, which made Windows enlarge and crop the image on scaled displays. SWGB Modern creates the game window as per-monitor DPI aware to avoid this.
- It leaves crashes in the game's main thread to EF's own reporter, and only adds a line to our log. It saves a crash dump for crashes in other threads. See [Crash reports](#crash-reports).
- EF replaces the engine's conversion of numbers (`0x632BAC`) with its own, after the mod has done the same. The mod leaves EF's version in place, because all EF players need the same rounding in network games.

### Speed of network games

EF uses very short [turns](GameEngine.md#turns), from about 34 ms. Each turn has three steps, so the game has to calculate a step about every 11 ms.

Normally, the mod lets the game wait for the screen after each picture. At 60 Hz, that takes 17 ms, which is too long here. In version 2.1.0 and older, this made EF's turns twice as long and slowed matches down by almost a fifth for all players. The mod now skips this wait in EF's network games.

EF sends its turns over TCP, so Windows takes care of lost messages. It confirms them with small UDP packets. The mod doesn't change any of this.

### Why network games lost sync

EF has a list that says which units may attack which others. It is in the file `Data\ground-to-air.txt`, and EF reads it when the game asks for the first time.

**The bug:** reading the file overwrites a processor register that still holds the type of the attacking unit. The first answer after the program starts can therefore be wrong.

**Why it matters in multiplayer:** the game asks this question not only in the simulation, but in other places too. So each PC asks for the first time at a different moment. If that moment is inside the simulation on only one PC, that PC gets a wrong answer and the others don't. For example, a predator attacks a worker on one PC and ignores it on the other. From then on, the two worlds are different and the match goes out of sync.

**The fix:** SWGB Modern saves the register while the file is read. All players need the mod for this, because a PC without it can still get the wrong answer.

For developers: the game's check is at `0x41C530`. It jumps to EF's code at `0x7B2170`, which reads the file at `0x7B21B0` and remembers that at `0x7B1800`. The test is `tools/test/firstattack.py`.

### Crash reports

EF runs the whole game inside a block of code that catches crashes (`__try` in `efpatch.dll`). When the game crashes, it calls `SendReport` in `crashrpt.dll`. That writes a report to a folder named `battlegrounds_x2.exe_1.5.5.0_<date>_<time>` in the `%TEMP%` folder and closes the game.

This only works for the game's main thread. If any other thread crashes, such as the one that draws the picture, EF doesn't notice, and the game closes without a report.

**What the mod does:** it hooks `SendReport` and writes a line that starts with `CRASH:` to our log. EF then writes its report as usual. For crashes in other threads, the mod saves [its own crash dump](HowItWorks.md#safety). Up to version 2.1.6, the log contained nothing about any crash in EF.

For developers, in EF 1.5.5: the filter of the `__try` block is at `0x10031890` in `efpatch.dll`. `crashrpt.dll` is loaded after our DLL, so the mod waits for it with `LdrRegisterDllNotification`. `crashrpt.dll` can also watch the whole process and block other crash handlers (`0x100023CD`, `0x10001888`), but EF doesn't turn that on. The test is `tools/test/efcrash.py`.

### Crash when somebody joins

In EF 1.5.5, the game of the player who created the room can crash at the moment another player joins. This happened in 3 of about 60 test rooms. The other player then waits on the loading screen until they press Esc, because [joining has no time limit](GameEngine.md#joining-a-game).

**The bug:** for each new player, the original game clears a list of messages (`0x4373A6` to `0x4373C5`). EF numbers its messages differently and wants to skip this part, so `efpatch.dll` writes a jump over it. A second change then goes to the same address, most likely by mistake, and makes the jump three bytes shorter. The program now lands in the middle of an instruction, at `0x4373C3`. What it finds there is still a valid instruction, but it changes a byte of memory that doesn't belong to it. Often nobody notices. If no memory is in use at that place, the game crashes.

**The fix:** SWGB Modern restores the first jump, but only if it finds exactly these bytes. EF makes its changes after our DLL is loaded, so the mod does this a little later, when the game opens its window. The player who creates the room needs the mod for this. Others can't prevent the crash.

EF's own crash reporter catches the crash and closes the game. See [Crash reports](#crash-reports).

For developers: `efpatch.dll` writes both jumps next to each other. The first one is `EB 1E` (to `0x4373C6`) and the second one is `EB 1B` (to `0x4373C3`). The bytes `00 75 EC` there mean `add [ebp-14h], dh`, and `ebp` is the engine's network object. The test is `multiplayer.py join_ef`. It puts an instruction at that place that always crashes.

### Text rendering

EF's *Alternative Text Rendering* patches the Windows functions `TextOutA`, `DrawTextA`, `GetTextExtentPoint32A` and their wide versions. It draws text with DirectWrite **directly into the game's frame, at the game's resolution**. From then on the text is just pixels, so scrolling, fog and overlapping windows affect it like anything else.

HD text keeps the text separate and draws it on top at your screen's resolution. It looks sharper whenever the image is scaled up, which is always the case in the 800×600 menus. In return, the mod has to track which parts of each text are still visible in every frame. A mistake there shows up as a leftover or cut-off letter.

If the game runs at your monitor's native resolution, both methods draw text at the same size.

### Features inspired by EF

These were implemented independently, without EF's code or assets.

**60 fps.** Three limits keep the original game at 20 fps:

1. The world update function (`0x61e7f0` in Clone Campaigns; handles unit positions and animation) returns early if less than 50 ms has passed: `cmp eax,32h` at `0x61e92a` (base game: `0x61acaa`).
2. The game screen limits the main view to one update per 100 ms (`0x4f2fd7`) and the minimap to one per 333 ms (`0x4f2f17`).
3. A `WM_TIMER` fires every 50 ms (`SetTimer(hwnd, 1, 50)` at `0x4251c5`).

EF's executable ships with the first limit at 16 ms. With "Enable FPS" off, efpatch sets it to 32 ms. With it on, efpatch also sets the minimap to 100 ms and a panel refresh of 500–2000 ms (`0x5ddb73`) to 100 ms. This was found by comparing EF's patched code in memory with the option on and off.

SWGB Modern changes all three limits when `GameFPS=60`. With a walking unit, this gives 59.8 distinct frames per second, compared with 22.7 at the original setting. Units move based on elapsed time, so the in-game clock still runs at the same 1.5x "Normal" speed.

**Widescreen panel.** EF keeps the unit grid on the left and the minimap and buttons on the right, and widens the info panel between them. SWGB Modern does the same at runtime by rewriting the "Resolution Specific Rects" table (resource 53290) and generating wider panel images in memory. EF ships redrawn art, while SWGB Modern widens the game's own art. Nothing is written to disk. The setting is `[Widescreen] PanelStyle`.

**Automatic resolution.** The launcher suggests a game resolution based on your monitor and the selected scale.

**Crash reports.** SWGB Modern saves them locally in `Game\SWGBModern\logs\crash dumps` instead of uploading them.

**Separate volume.** A virtual mixer routes the CD music slider to the ogg player and the sound slider to the audio engine.

### Features not included

- Keydown object hotkeys, DirectWrite text, 640×640 maps, scenario editor unlocks and autosave, and EF's content and AI fixes. These either change game content or require deeper engine changes that could cause multiplayer sync problems.
- EF's multiplayer turns. EF also changes the messages between the players, so it only works if everyone has EF. For Clone Campaigns and the base game, SWGB Modern has [its own solution](Multiplayer.md#shorter-turns), which also works with players who don't have the mod.
