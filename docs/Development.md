# Building and testing

## Building

You need:

- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) with the i686 target
- The .NET 11 SDK. The scripts also look for it in `~/.dotnet`, where you can install it without administrator rights.
- Python 3.15
- Git Bash
- The Vulkan SDK (optional, for compiling the SPIR-V shaders)

```bash
./build.sh            # builds ddraw.dll and dsound.dll into build/out
./package.sh          # builds the launcher with both DLLs embedded:
                      # dist/SWGBModern.exe and dist/SWGBModern-linux-x64
```

## Testing

```bash
py -3.15 tools/test/run.py quick   # under a minute, doesn't need the game
py -3.15 tools/test/run.py all     # about 20 minutes, takes over your mouse and screen for a part of it
py -3.15 tools/test/run.py changed # quick, plus the game tests for the files you changed
py -3.15 tools/test/run.py fog     # only the tests with this word in their name
py -3.15 tools/test/run.py failed  # only the tests that failed last time
py -3.15 tools/test/run.py ef      # only the Expanding Fronts part, about 5 minutes
py -3.15 tools/test/run.py all --free   # leaves out the tests that need the mouse and screen
py -3.15 tools/test/run.py all --screen # only those
py -3.15 tools/test/run.py all --version=steam     # the game tests as another version: steam, gog-old or steam-real
```

**`quick`** doesn't need the game. It runs the DLLs with a small test program whose correct output is known. It checks:

- maps, fog, scrolling, panels and overlapping text
- how long eight messages take while the picture behind them changes
- whether anything is left of a hint after the cursor has moved over it many times
- how much memory the recording of *Diagnostics* takes at 3840x2160
- that scrolling behind unchanged messages doesn't draw them again
- that a scrolled technology tree looks the same as one that was drawn again completely
- damaged image data
- the mod's faster number conversion, compared with the engine's own
- the faster calculations for large battles, compared with the engine's own
- the check which parts of a text are still on the screen, compared with a simple version
- the mod manager, on a fake game folder
- that failing renderers get disabled
- the documents and the launcher's translations

**`all`** also runs the real game. It needs these folders:

| Folder | What it is for |
|---|---|
| `../Game`, or the folder in `SWGB_GAME` | A copy of Clone Campaigns. The tests restore its files afterwards. |
| `../_test_ef/Game` | A copy of Expanding Fronts. Without it, `all` fails. Your EF settings are restored afterwards. |
| `../swgb-versions/gog-old/Game` | Only for `--version=gog-old`: the `win32.dll` of GOG's old version |
| `../swgb-versions/steam/Game` | Only for `--version=steam-real`: Steam's own programs. Steam must be running. Takes about 20 minutes. |

`--version=steam` doesn't need Steam. It uses an imitation that starts in the same way.

`all` covers:

- smooth scrolling, also when the game is too slow for the screen, zoom and smooth fog
- HD text in the Databank, the technology tree, the score display and the Objectives window
- pixel-by-pixel comparison of all six renderers, and their CPU usage in the menus
- handles, windows and memory after several battles, which must not grow. [Files that the game itself leaves open](GameEngine.md#what-the-game-leaves-open) are only shown.
- partial screen updates compared with full redraws
- windowed mode, desktop resolution changes and quitting during the intro
- the 4 GB option. The test blocks all free memory below 2 GB, so the game has to use the memory above it.
- network games between two copies of the game
- invalid settings, arrow keys, mouse lock and clean shutdown

### Network games

```bash
py -3.15 tools/test/multiplayer.py               # all scenarios except Expanding Fronts, about 28 minutes
py -3.15 tools/test/multiplayer.py line vanished # only these
```

Two to eight hidden copies of the game play against each other on one PC. They run in `../_test_net`, and their connections never leave the computer. All players give orders. Meanwhile, the test reads the engine's [checksums](GameEngine.md#out-of-sync) from each game and compares them.

| Scenario | What it tests |
|---|---|
| `settings` | Every option on against every option off, with a computer player |
| `eight`, `four`, `two` | 8 players, 4 players with 4 computer players, and 2 players with 6 |
| `unmodded` | A player with the mod against one without it. Needs cnc-ddraw in `../_wrappers/Game_cnc`. |
| `versions` | The 4 GB copy against the Steam version (stand-in) |
| `base`, `ef` | The base game and Expanding Fronts |
| `overlap` | Two changes of the turn length that arrive together must not put the players [out of sync](Multiplayer.md#shorter-turns-on-bad-connections) |
| `unlucky`, `unlucky_base`, `unlucky_ef` | Forces the random number that [crashed the original at the start of a match](GameEngine.md#the-crash-at-the-start-of-a-match). The match must start normally. |
| `noanswer`, `noanswer_base`, `noanswer_ef` | The host's game stands still while somebody joins. [After 30 seconds](Multiplayer.md#joining-a-game), the player must be back in the menu and able to join later. |
| `join_ef` | Puts an instruction that always crashes at the place where [Expanding Fronts crashed when somebody joined](ExpandingFronts.md#crash-when-somebody-joins). The host must not get there. |
| `gungans` | A map on which [the Gungan bug](Multiplayer.md#gungans) puts the players out of sync |
| `rule`, `rule_ef` | [The same camera for all](Multiplayer.md#the-same-camera-for-all), with three different screen sizes |
| `ownview` | The host has a fixed view, but doesn't give it to the others. They must keep their own. |
| `scroll`, `scroll_ef` | The map must move by the same distance in every picture that reaches the screen. Also in Expanding Fronts. |
| `lost` | A message gets lost. The game must not stop for long. |
| `away` | A player switches to another program for a while. The others must not have to wait. |
| `menu`, `menu_base`, `menu_ef` | A player opens the game menu and the chat window, and then switches to another program. The battlefield must keep moving, the other player must not have to wait, and both worlds must stay the same. |
| `saved` | Saving a network game, leaving, loading it and playing on |
| `line` | A slow connection that loses packets |
| `fast`, `fastall`, `fastline` | `FastTurns` against a player without the mod, with the mod on both sides, and on a slow connection. The turns must be short and the game must not run faster than the original. |
| `difference` | One world is changed on purpose. The test and the log must notice it. |
| `vanished` | One player's game is ended suddenly |
| `again` | The game menu, leaving, a second match, then a single-player mission |

Windows' [helper for finding rooms](GameEngine.md#finding-a-game) ends itself when the last game that opened a room has closed. If another match opens a room at that moment, nobody finds it. The tests therefore sign themselves up with the helper, so it keeps running until all matches are over. The scenario `host` checks this. The game that opens the first room also starts the helper. The tests must not close the helper together with that game, because the other matches still need it.

These tests can't replace a match between real PCs. They don't cover routers, firewalls, Wi-Fi and the internet.

If a real game went out of sync, compare the logs of two players:

```bash
py -3.15 tools/test/netlogs.py <log 1> <log 2>
```

It shows the first step in which the two worlds were different, and which orders, random numbers and units were involved.

```bash
py -3.15 tools/test/netbench.py                  # Expanding Fronts and FastTurns on six lines, about 18 minutes
py -3.15 tools/test/netbench.py original fast lan # only these
```

`netbench.py` measures how fast network games are. It compares the original game, the mod and Expanding Fronts (`ef` is without the mod, `ef+mod` with it).

It imitates six connections: a perfect one, a slow one, and four that are slow and also lose packets. It measures:

- the time from a click until the unit moves on both PCs
- the average and the longest turn
- the game speed, and how long the slow start of a match takes
- how much data is sent

To see every packet, set `SWGBM_PACKETS` to an empty folder before you start a match. `netpackets.py <folder>` then lists what each game sent, by kind of message.

If a game closes during a test without a line in its log, set `SWGBM_ENDS` to an empty folder. Each game then writes there which call ended it, and where that call came from.

### Fuzzing

```bash
tools/test/sanitize.sh [seconds] [seed]   # about 1 minute, doesn't need the game
```

This builds both DLLs with AddressSanitizer and UndefinedBehaviorSanitizer. It then makes random DirectDraw, DirectSound and window calls, including invalid ones, in each of the six renderers. *Diagnostics* is on, and it also saves captures. At the end, it checks that the DLLs have closed what they opened. The memory around every surface is poisoned, so writing even one row too far is caught. Reuse a seed to repeat the same sequence of calls.

### Other scripts

| Script | Purpose |
|---|---|
| `tools/test/look.py` | Takes screenshots of common scenes |
| `tools/test/play.ps1` | Clicks PLAY in the launcher for one or more test copies of the game. It uses separate settings. |
| `tools/check_docs.py` | Checks the links in the documents, that the README has the same structure in every language, the table of settings, the log messages in Troubleshooting, and the names of buttons and options from the launcher. Part of `quick`. |
| `tools/test/window` | Draws every tab and dialog of the launcher in every language and saves the pictures. No text may be cut off, with the font of Windows and with the wider one that the launcher uses on Linux. Texts that only some PCs show, such as those about DirectPlay, are tested too. Doesn't need a screen. On Linux, it also tests how the launcher uses Wine. Part of `quick`. |
| `tools/test/linux.sh <file>` | Starts the finished launcher on Linux, on Wayland and on X11 |
| `tools/test/wine.sh <python> <game> wayland` | Runs the game tests on Linux, on Wayland or `x11`. It needs the Windows version of Python, which runs in Wine. The game folder must be a copy. |
| `tools/test/winekit.sh <file>` | Packs the tests and the built DLLs for `wine.sh` on another PC |
| `tools/test/perf.py` | Measures CPU usage |
| `tools/test/compare.py <folder>` | Benchmarks the mod against another `ddraw.dll`, such as cnc-ddraw. See [Performance](Performance.md). |
| `tools/test/vkcheck.sh` | Runs the Vulkan renderer with the Vulkan validation layer |
| `tools/test/viewlimit.py [program] [own]` | Tests [the fixed view of the map](Settings.md#how-much-of-the-map-you-see) in a campaign, a single battle and the scenario editor. `own`: with EF's own resolution patch. |
| `tools/test/pausekey.py [program]` | Presses F3 and the Pause key, right after the start of a battle and quickly one after the other. Every press must count. On Linux, use `wine.sh` for it: with X11, Wine loses some quick Pause presses that a program makes with `SendInput`, whatever scan code they have. Presses from the Linux desktop all count: 64 of 64, 80 and 150 ms apart. The cause is not known. |
| `tools/test/scrollkeys.py [program] [folder] [picture]` | Scrolls with Ctrl+Right and Shift+Alt+J as shortcuts. The original game crashes with them. `picture`: the mod changes only the picture. |
| `tools/test/alttab.py [program] [folder]` | Switches to another window with the real Alt+Tab, a quick one and the Windows key. The battle must stand still until the menu is closed. The game starts while another window keeps the focus, so the mod has to ask twice for it. Needs the screen. |
| `tools/test/wayland.py [program] [folder]` | The same for Wayland, on Windows: `SWGBM_WAYLAND=1` turns on the mod's code for it, and the test sends the messages that Wine sends |
| `tools/test/screenrate.py [folder]` | Gives the mod a wrong refresh rate (`SWGBM_HZ`). It must measure the right one. Needs the screen. |
| `tools/test/efcrash.py battlegrounds_x2.exe` | Crashes Expanding Fronts on purpose, in the main thread and in another one. Both must be [in the log](ExpandingFronts.md#crash-reports). |
| `tools/test/guard.sh` | Tests the logic that disables failing renderers |
| `tools/test/failures.sh` | Tests without the game that a crash at the very start leaves a dump, and that another renderer is used when Direct3D 11 can't create one of its objects |
| `tools/test/safestart.py` | Tests the same thing by killing the real game during startup |
| `tools/crashinfo.py <dump> [map]` | Reads a crash dump. To see the names of the mod's functions, add the `ddraw-v….map.gz` file from the same release, or `build/out/ddraw.map` for your own build. |
| `tools/dllversion.py <file>` | Prints the version of a built DLL and the commit it comes from |
| `tools/sigfind.py` | Finds the patch locations in other builds of the game using byte signatures |

## Checks on GitHub

- **Checks** runs for every push to `main` and every pull request, on Windows Server 2025 and 2022. It builds everything, runs `quick` and `sanitize.sh`, and opens every tab of the launcher (`tools/test/launcher.ps1`). Screenshots of the tabs are attached to the run. On Ubuntu, it runs the launcher's Linux tests on Wayland and on X11.
- **Weekly** does the same with 15 minutes of random calls and a new seed each time. If it fails, the log shows the seed that repeats the problem. It also checks the launcher's packages for known security problems.
- **CodeQL** looks for security mistakes in the code and the workflows.
- **Release** runs when a version tag is pushed. It builds and tests that version, signs a record of where the file was built, and prepares a draft release. Drafts are published by hand.
- **Published release** downloads a new release the way a player does, for Windows and for Linux. It compares the checksums, checks where the files were built and starts both launchers.

To check that a downloaded `SWGBModern.exe` was built from this repository, use the [GitHub CLI](https://cli.github.com/):

```bash
gh attestation verify SWGBModern.exe --repo kosherclerk/swgb-modern
```

This works for versions after 2.0.2.

If you plan to push, turn on the check that stops commits containing your Windows user name, e-mail address, user folder or an access token:

```bash
git config core.hooksPath .githooks
```
