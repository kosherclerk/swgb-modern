# Troubleshooting

## The game does not start, or closes again

1. **Start it once more.** If a graphics driver crashes the game twice in a row, the mod uses another renderer at the third start.
2. **Choose a renderer yourself:** Display tab, *Graphics API*. *Software* needs no graphics card and shows whether the driver is the cause.
3. **Look for another `ddraw.dll`.** cnc-ddraw, dgVoodoo2 and others use the same file name. *Install / Repair* puts the mod's own files back and keeps a copy of what it replaces.
4. **Expanding Fronts:** its *Window Mode* has to be off. The launcher says so and can change it (*EF settings...*).

## The mod cannot be installed

Windows protects `Program Files`. Run the launcher once as administrator, or move the game to a folder of your own. The game must be closed.

## Picture

| What you see | What helps |
|---|---|
| Uneven pixels | the scale is not a whole number: choose the *Sharp* filter, or a scale marked *pixel-perfect* |
| Everything is small | choose a higher scale on the Display tab; the interface has a fixed size in pixels |
| Menus have black bars at the sides | they are 800×600 by design and are only enlarged |
| Text looks odd or something is left behind | switch *HD text* off to compare, and please report it with a capture (below) |
| Movement is not smooth | Fixes tab: redraw rate 60; Display tab: VSync on |

## Sound

- **The volume sliders do nothing to Windows any more:** that is intended, see the Audio tab.
- **Crackling:** raise *Latency* on the Audio tab.
- **No sound at all:** switch the mod's sound engine off to try Windows' own.

## Multiplayer

- LAN and IP games need Windows' optional *DirectPlay*; the Fixes tab can turn it on.
- All players need the same *rules code* (Mods tab). Otherwise the game goes out of sync.
- The mod changes nothing in the course of a network game, so by design players with and without it can play together.

## Reporting a problem

1. Updates tab: turn on *Diagnostics*.
2. Play, and press **Ctrl+Shift+F12** when it happens.
3. *Open captures* shows a folder with a short video, pictures and `summary.txt`. Attach them to an [issue](../../../issues).

After a crash there is also a file in `CrashDumps` in the game's folder (*Open crash dumps*). It is a copy of part of the game's memory, helps a lot, and may contain your player name and the paths of your folders. The newest ten are kept. The mod sends nothing by itself.

## Files the mod adds to the game's folder

| File | |
|---|---|
| `ddraw.dll`, `dsound.dll` | picture and sound |
| `SWGBModern.ini` | [settings](Settings.md) |
| `SWGBModern.log` | written if the log or diagnostics are on |
| `SWGBModern.start` | exists while the game starts, or as long as a renderer is left out |
| `CrashDumps`, `SWGBModern` | crash reports; captures and other generated files |
| `*.4gb.exe` | copy of the program, only with the 4 GB option |

*Uninstall* on the Play tab removes them and puts back whatever they replaced. It asks whether settings and crash reports should go too.
