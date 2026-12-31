# Troubleshooting

## The game doesn't start, or closes right away

1. **Try again.** If your graphics driver crashes the game twice in a row, the mod switches to a different renderer on the third launch.
2. **Pick another renderer** under *Renderer* at the end of the Display tab. *Software* doesn't use the graphics card. If it works, the problem is probably your graphics driver.
3. **Check for another `ddraw.dll`.** cnc-ddraw, dgVoodoo2 and similar tools use the same file name. *Install / Repair* puts the mod's files back and keeps a backup of whatever was there.
4. **Playing Expanding Fronts?** Its *Window Mode* option must be off. The launcher warns you about this and can turn it off for you (*EF settings...*).
5. **Does Windows offer to install DirectPlay?** Install it. The game needs this optional Windows feature. The launcher checks for it when you click Play and can install it for you.
6. **Clone Campaigns runs in the background without a window?** GOG installers from around 2014 include an old `win32.dll` that can prevent the game from starting on Windows 10 and 11. Start the game from the launcher. It uses a corrected copy of the file.
7. **Still no window?** The launcher notices this after about 25 seconds (90 for Expanding Fronts), saves details to its log and offers to end the game. Please report it (see below).

## The launcher doesn't start after an update

The update keeps the previous launcher until the new one has started. Look for `SWGBModern.exe.old` in the launcher's folder. Delete the new `SWGBModern.exe`, rename `SWGBModern.exe.old` to `SWGBModern.exe` and start it. Then please [report the problem](#reporting-a-bug).

## The update check fails with "403 (rate limit exceeded)"

GitHub answers only 60 requests per hour from one network, and launchers up to 2.1.4 need one for every check. Everyone in your network, or behind the same VPN, shares this limit. Try again an hour later, or download the newest version from the [release page](../../../releases/latest). Since 2.1.5, the check doesn't use up this limit. Only *Choose version...* still can.

## The mod won't install

Windows protects `Program Files`. Run the launcher once as administrator, or move the game to another folder. Make sure the game is closed.

## Graphics

| Problem | Fix |
|---|---|
| Pixels look uneven | Set *Filter* on the Display tab to *Automatic (recommended)*. |
| Everything is too small | Pick a higher percentage under *Size of the game* on the Display tab. To keep a wide view of the map, also set *Units on the map* to *Smaller, to see more of the map*. |
| Black bars beside the menus | This is normal. The menus are 4:3 and are only scaled up. |
| Text looks wrong or leaves traces behind | Turn off *HD text* to see if that's the cause, then please report it (see below). |
| The game has a pink or empty area next to the bottom panel | You have version 2.1.0 or older and a game resolution with fewer than 1024 lines, such as 1366x768. Update the mod, or choose a larger resolution. |
| Movement isn't smooth | Set the game frame rate to 60 on the Fixes tab and turn on VSync on the Display tab. |
| Low frame rate in a long Expanding Fronts battle | If the frame rate drops more and more, and it's fine again after a restart, you have the [text bug](HowItWorks.md#hd-text) of version 2.1.5 and older. Scores (F4), the clock (F11) and messages also made these versions slow. Use a newer version. Until then, save the battle and restart the game, or turn off *HD text*. In very large battles, [the game itself needs the time](GameEngine.md#large-battles). [Turn off EF's 60 fps option](ExpandingFronts.md#low-frame-rate-in-large-battles) or choose a lower game speed. |

## Sound

- **The in-game sliders no longer change the Windows volume.** That's intentional. You can change it on the Audio tab.
- **Crackling:** increase *Latency* on the Audio tab.
- **No sound:** turn off the mod's audio engine to see if standard Windows audio works.

## Multiplayer

- LAN and direct IP games need DirectPlay, an optional Windows feature. You can install it on the Fixes tab. On Linux, click *Set up...* on the Play tab. The launcher [downloads it for you](Linux.md#multiplayer).
- **A game goes out of sync.** The most common reason is that the players' files are different. Click *Multiplayer check...* on the Play tab and compare codes with the other player. It tells you which files don't match.
- **It goes out of sync although the files are the same.** Make sure that everyone has the newest version of the mod. It fixes [two bugs](Multiplayer.md#out-of-sync-games) that cause this. A player without the mod can still trigger them.
- **The host's game closes when somebody joins, in Expanding Fronts.** This is [a bug in Expanding Fronts](ExpandingFronts.md#crash-when-somebody-joins). The mod fixes it since version 2.1.6. The player who creates the game needs the mod.
- **You join a game and the loading screen never ends.** The host's game has probably closed, and your game doesn't notice it. Press Esc to go back to the main menu.
- **"Unable to join game."** The connection to the host failed. This can happen when one of the two PCs is very busy. Click OK and join again.
- **Units react slowly to orders.** The player who creates the game needs the mod, with *Faster orders in multiplayer* turned on. This option is on the Fixes tab and is on by default.
- **Other players see more of the map.** They play at a larger resolution. The player who creates the game can choose a size under *View of the map* on the Display tab and check the box below it. This gives everyone with the mod [the same view](Settings.md#the-same-camera-for-all-players).
- **Some players don't have the mod.** That's fine. Players with and without the mod can play together.

**Reporting a network problem.** Turn on *Write a log file* on the Fixes tab on every PC, play until the problem appears, and send the logs of all players. The log shows when players left, when the game waited for others and whether the PCs stayed in sync. It doesn't contain player names. If you want to look yourself, search for `OUT OF SYNC`. There is also [a script](Development.md#network-games) that compares the logs of two players.

## What the log tells you

Turn on *Write a log file* on the Fixes tab and start the game. The log is `SWGBModern\logs\SWGBModern.log` in the game folder. The first line shows the version of the mod.

| In the log | What it means | What to do |
|---|---|---|
| `setting not valid:` | A value in `SWGBModern.ini` can't be used. The line shows the setting and the default that is used instead. | Correct it in the launcher or in the file. [Settings](Settings.md) lists the values. |
| `none left out` | All changes to the game's program are in place. | Nothing |
| `LEFT OUT because this program is different` | Some changes didn't fit your version of the game, so the mod skipped them. The line lists them. The game should still run, but without these improvements. | Report it and mention where your game comes from. |
| `ddraw loaded into Unknown` | The mod doesn't know this program. It draws the picture, but changes nothing in the game. | Start one of the [supported versions](HowItWorks.md#game-versions). |
| `graphics card:` | The graphics card and the version of its driver, with Direct3D. OpenGL and Vulkan write them in a line that starts with `GL:` or `Vulkan:`. | Nothing |
| `Direct3D: no` | The graphics driver couldn't create something that the renderer needs. The mod tries again, and then uses another renderer. | Update your graphics driver, or choose another *Renderer*. |
| `a picture could not be shown` | The graphics driver refused to show a picture. A few times are harmless. | If the picture stays black, choose another *Renderer*. |
| `(fallback)` | The chosen renderer didn't start, so the mod uses another one. | Update your graphics driver, or choose another *Renderer*. |
| `is left out, it failed repeatedly` | This renderer crashed twice while starting. | Choose another *Renderer* on the Display tab. |
| `present failed, recreating` | The graphics driver was reset. Once is harmless. | If it happens often, update your driver or choose another *Renderer*. |
| `could not be played` | Windows can't play one of the game's videos. | Start the game from the launcher. It offers to convert the videos. |
| `device lost or unavailable, retrying` | There is no sound device, or it was disconnected. The sound comes back when there is one. | Check the sound output in Windows. |
| `waiting for the other players` | The game has stopped because the next turn of another player hasn't arrived. | If it happens often, check the network connection. |
| `OUT OF SYNC` | The PCs no longer agree about the state of the game. | See [Multiplayer](#multiplayer). |
| `DirectPlay error` | Windows' network library DirectPlay reported a problem. The line shows the error number and what the game was doing, for example `Join MP Game`. One line while you look for games or join one can be harmless. | If joining fails, try again. See [Multiplayer](#multiplayer). |
| `CRASH:` | The game crashed. The line shows the version of the mod and the place in the program. | Report it with the crash dump. If the line names Expanding Fronts, the report is in the newest `battlegrounds_x2.exe_…` folder in `%TEMP%`. |

## Reporting a bug

1. Turn on *Diagnostics* on the Updates tab.
2. Play until the problem appears, then press **Ctrl+Shift+F12**.
3. Click *Create bug report...* on the Updates tab and include the latest capture. It holds a short video, screenshots and a `summary.txt`. Attach the ZIP file to a [GitHub issue](../../../issues).

If the game doesn't start, click *Create bug report...* right away. The file lists your Windows version, processor, graphics card, settings and what happened at the start. Your Windows user name, the PC's name and e-mail addresses are removed. The launcher only saves the file. It doesn't send it anywhere.

If the game crashed or got stuck, include the latest crash dump too. Crash dumps contain part of the game's memory, which can include your player name and folder paths. The mod keeps the 10 newest and never uploads anything.

## Files added to the game folder

| File | Purpose |
|---|---|
| `ddraw.dll`, `dsound.dll` | Graphics and sound |
| `SWGBModern.ini` | [Settings](Settings.md) |
| `SWGBModern.start` | Keeps track of renderers that crashed. Usually only exists while the game is starting. |
| `SWGBModern\logs` | `launcher.log`, crash dumps and captures. If logging is on, also the game's log `SWGBModern.log` and the one from the previous start. |
| `SWGBModern` | The logs folder, backups of replaced files, `save backups` with older versions of your saved games, and converted videos |
| `*.4gb.exe`, `*.swgbm.exe` | Copies of the game executable, if you use the 4 GB option or your version of the game [needs one](HowItWorks.md#game-versions) |
| `swgbm.dll`, `SWGBModern.Music`, `battlegrounds_x1.exe.manifest` | Corrected music file, and the files that make the game load it. Only for GOG's old version. |

The launcher keeps its own settings in `%APPDATA%\SWGBModern` and unpacks itself into `%TEMP%\.net\SWGBModern` (about 120 MB) at its first start. If it hasn't found the game yet or can't write to the game folder, its log is in `%APPDATA%\SWGBModern` too.

*Uninstall* on the Play tab removes these files and restores anything they replaced. It asks whether you want to keep your settings, logs, crash dumps and captures. Your saved games and their backups are never touched, and versions on the Mods tab keep their own copy of the mod.
