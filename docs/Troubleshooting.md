# Troubleshooting

## The game doesn't start, or closes right away

1. **Try again.** If your graphics driver crashes the game twice in a row, the mod switches to a different renderer on the third launch.
2. **Pick another renderer** under *Renderer* at the end of the Display tab. *Software* doesn't use the graphics card, so if it works, the driver is the likely culprit.
3. **Check for another `ddraw.dll`.** cnc-ddraw, dgVoodoo2 and similar tools use the same file name. *Install / Repair* puts the mod's files back and keeps a backup of whatever was there.
4. **Playing Expanding Fronts?** Its *Window Mode* option must be off. The launcher warns you about this and can turn it off for you (*EF settings...*).
5. **Does Windows offer to install DirectPlay?** Install it. The game needs this optional Windows feature. The launcher checks for it when you click Play and can install it for you.
6. **Clone Campaigns runs in the background without a window?** GOG installers from around 2014 include an old `win32.dll` that can stop Windows 10 and 11 while they load the game. Start the game from the launcher, which works around it without changing the file.
7. **Still no window?** The launcher notices this after about 25 seconds (90 for Expanding Fronts), saves details to its log and offers to end the game. Please report it (see below).

## The mod won't install

Windows protects `Program Files`. Run the launcher once as administrator, or move the game to another folder. Make sure the game is closed.

## Graphics

| Problem | Fix |
|---|---|
| Pixels look uneven | Set *Filter* on the Display tab to *Automatic (recommended)*. |
| Everything is too small | Pick a higher percentage under *Size of the game* on the Display tab. To keep a wide view of the map, also set *Units on the map* to *Smaller, to see more of the map*. |
| Black bars beside the menus | This is normal. The menus are 4:3 and are only scaled up. |
| Text looks wrong or leaves traces behind | Turn off *HD text* to see if that's the cause, then please report it (see below). |
| Movement isn't smooth | Set the game frame rate to 60 on the Fixes tab and turn on VSync on the Display tab. |

## Sound

- **The in-game sliders no longer change the Windows volume.** That's intentional. You can change it on the Audio tab.
- **Crackling:** increase *Latency* on the Audio tab.
- **No sound:** turn off the mod's audio engine to see if standard Windows audio works.

## Multiplayer

- LAN and direct IP games need DirectPlay, an optional Windows feature. You can install it on the Fixes tab. On Linux, click *Set up...* on the Play tab. The launcher [downloads it for you](Linux.md#multiplayer).
- **A game goes out of sync.** The most common reason is that the players' files are different. Click *Multiplayer check...* on the Play tab and compare codes with the other player. It tells you which files don't match.
- **It goes out of sync although the files are the same.** Make sure that everyone has the newest version of the mod. It fixes two faults of the game itself, one with Gungans and one in Expanding Fronts. A player without the mod can still cause them.
- **Units react too slowly to orders.** The player who creates the game needs the mod, with *Faster orders in multiplayer* turned on. It is on the Fixes tab and on by default.
- **Other players see more of the map.** Their resolution is larger. Choose a screen under *Everyone sees at most* on the Display tab, and everyone with the mod gets [the same view](Settings.md#the-same-camera-for-all-players).
- The mod doesn't change the multiplayer simulation, so it also works when other players don't use it.
- If you report a network problem, turn on *Write a log file* on every PC first, and send the logs of all players. The log shows when players left, when the game waited for others and whether the PCs stayed in sync. It doesn't contain player names. If you want to look yourself, search for `OUT OF SYNC`. [Building and testing](Development.md#network-games) describes a script that compares the logs of two players.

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
| `SWGBModern\logs` | `launcher.log`, the game's `SWGBModern.log` (if logging or diagnostics are on) and the one from the start before, crash dumps and captures |
| `SWGBModern` | The logs folder, replaced files, `save backups` with older versions of your saved games, and converted videos |
| `*.4gb.exe`, `*.swgbm.exe` | Copies of the game executable, if you use the 4 GB option or your version of the game [needs one](HowItWorks.md#game-versions) |
| `swgbm.dll`, `SWGBModern.Music`, `battlegrounds_x1.exe.manifest` | Corrected music file and what makes the game load it, only for GOG's old version |

The launcher keeps its own settings in `%APPDATA%\SWGBModern` and unpacks itself into `%TEMP%\.net\SWGBModern` (about 120 MB) at its first start. Its log is there too until it has found the game, or if it can't write to the game folder.

*Uninstall* on the Play tab removes these files and restores anything they replaced. It asks whether you want to keep your settings, logs, crash dumps and captures. Your saved games and their backups are never touched, and versions on the Mods tab keep their own copy of the mod.
