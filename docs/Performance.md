# Performance

## Compared with cnc-ddraw

| | Menu | | Battle, still | | Scrolling | | GPU | Memory | Pictures/s |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| | CPU | Mcycles/s | CPU | Mcycles/s | CPU | Mcycles/s | | | |
| cnc-ddraw 7.1 | 99.6% | 3471 | 98.7% | 3428 | 97.7% | 3427 | 2.2% | 87 MB | 10 |
| cnc-ddraw, `maxgameticks=60` | 99.6% | 3481 | 36.2% | 1251 | 35.8% | 1228 | 1.9% | 86 MB | 16 |
| Mod, plain, `IdleCPU=0` | 100.0% | 3502 | 6.5% | 152 | 9.0% | 179 | 2.1% | 88 MB | 16 |
| Mod, plain | 1.2% | 56 | 6.0% | 152 | 5.0% | 179 | 1.9% | 87 MB | 16 |
| Mod, 60 fps camera and units | 2.7% | 58 | 7.8% | 230 | 7.8% | 309 | 1.5% | 87 MB | 47 |
| Mod, 60 fps, 1920×1080 widescreen | 1.6% | 59 | 7.3% | 298 | 16.1% | 568 | 2.8% | 95 MB | 52 |
| Mod, every enhancement on | 1.6% | 59 | 16.7% | 484 | 37.1% | 1095 | 16.4% | 243 MB | 53 |

**Setup.** Ryzen 5 5600, Radeon RX 9070 XT, Windows 11, 3840×2160 at 60 Hz. Clone Campaigns 1.1, the same campaign mission. Medians of two rounds.

- *cnc-ddraw*: its default settings, except the nearest filter in place of its default bicubic one, so that both show the same picture. The second row also uses its game speed limiter.
- *Plain*: 800×600 like the original, nearest filter, original redraw rate and camera, Windows' own DirectSound.
- *Every enhancement*: widescreen, 60 fps, FSR filter, HD text, smooth fog, zoom turned on (at 100%), the mod's sound engine.

**Reading it.** CPU is the share of one core; it is measured in steps of 1/64 s, so small values are rough. Mcycles/s (million CPU cycles per second) does not depend on the clock speed and is the better number to compare. *Pictures/s* counts different pictures on the screen while the camera moves; the sampling itself misses a few.

**Why the difference.** The game waits by asking for the time in a loop, which keeps one core busy. cnc-ddraw is made for hundreds of games and leaves that loop alone unless its limiter is on. This mod knows this one engine and lets it sleep until something is due. The loop costs power and heat rather than speed: on a fast PC the game is playable either way.

## What each option costs

Million cycles per second at 1920×1080 and 60 fps, now and in version 1.8.1:

| | Still | Scrolling | Scrolling in 1.8.1 |
|---|---:|---:|---:|
| HD text | 350 | 726 | 1390 |
| HD text, smooth fog, zoom and FSR | 472 | 1007 | 1705 |

## The renderers

Million cycles per second at 1920×1080 on a 4K screen, 60 fps and the Sharp filter, now and in version 1.8.4 where it differs clearly:

| | Menu | Still | Scrolling |
|---|---:|---:|---:|
| Direct3D 11 | 40 | 262 | 590 |
| Direct3D 10.1 | 38 | 282 | 625 |
| Direct3D 12 | 48 (3500) | 277 | 550 |
| OpenGL | 45 | 312 | 632 |
| Vulkan | 54 (3530) | 311 | 631 |
| Software | 153 (900) | 490 (914) | 1950-2360 (2713) |

One run differs from the next by about 5%, scrolling with the software renderer by 10%. In the menus a thread of AMD's 32-bit driver kept a whole core busy with Direct3D 12 and Vulkan; it asks for something in a loop, and the mod now lets it sleep between two questions. Only AMD's driver was tested. The software renderer scales with its own code instead of Windows' and redraws only what changed, which also brought its menu from 5 to 19 pictures per second.

The FSR filter costs almost no CPU, but it is most of the GPU load (15% alone, 3% for everything else). Zooming out makes the game draw a larger battlefield, which costs CPU in proportion.

## Measuring it yourself

The scripts drive the real game and take over mouse and screen.

```bash
cd tools/test
python compare.py <folder with cnc-ddraw's ddraw.dll and ddraw.ini> 2   # the first table
python perf.py --dlls <folder with an older build> Enhancements.HDText=1 # new build against old
python profile.py scroll Enhancements.HDText=1                           # where the time goes
```
