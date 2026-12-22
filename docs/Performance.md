# Performance

## Compared with cnc-ddraw

| | Menu | | Battle | | Scrolling | | GPU | Memory | FPS |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| | CPU | Mcycles/s | CPU | Mcycles/s | CPU | Mcycles/s | | | |
| cnc-ddraw 7.1 | 99.6% | 3471 | 98.7% | 3428 | 97.7% | 3427 | 2.2% | 87 MB | 10 |
| cnc-ddraw, `maxgameticks=60` | 99.6% | 3481 | 36.2% | 1251 | 35.8% | 1228 | 1.9% | 86 MB | 16 |
| Mod, original look, `IdleCPU=0` | 100.0% | 3502 | 6.5% | 152 | 9.0% | 179 | 2.1% | 88 MB | 16 |
| Mod, original look | 1.2% | 56 | 6.0% | 152 | 5.0% | 179 | 1.9% | 87 MB | 16 |
| Mod, 60 fps | 2.7% | 58 | 7.8% | 230 | 7.8% | 309 | 1.5% | 87 MB | 47 |
| Mod, 60 fps, 1920×1080 widescreen | 1.6% | 59 | 7.3% | 298 | 16.1% | 568 | 2.8% | 95 MB | 52 |
| Mod, all enhancements | 1.6% | 59 | 16.7% | 484 | 37.1% | 1095 | 16.4% | 243 MB | 53 |

**Test setup:** Ryzen 5 5600, Radeon RX 9070 XT, Windows 11, 3840×2160 at 60 Hz. Every row uses the same Clone Campaigns 1.1 mission and shows the median of two runs.

**Configurations**
- **cnc-ddraw** uses its default settings, except for the scaling filter. It is set to nearest instead of bicubic so that both show the same image. The second row also turns on its game speed limiter.
- **Original look** is 800×600 with the nearest filter, the original frame rate and scrolling, and Windows' own DirectSound.
- **All enhancements** is widescreen at 60 fps with FSR, HD text, smooth fog, zoom (at 100%) and the mod's audio engine.

**Units**
- **CPU** is the share of a single core. Small values are approximate because Windows measures CPU time in steps of about 16 ms.
- **Mcycles/s** is millions of CPU cycles per second. It doesn't depend on clock speed, so it's the better number for comparisons.
- **FPS** counts how many different frames appear on screen while the camera is moving. The measurement misses a few frames, so the real number is slightly higher.

**Why is the difference so big?** While the game waits, it checks the time in a tight loop, which keeps one CPU core busy. cnc-ddraw supports hundreds of games and leaves this loop alone unless you turn on its limiter. SWGB Modern is written for this engine and can safely put the game to sleep until there is work to do. On a fast PC the game is playable either way. The main benefits are lower power use and less heat.

## Cost of each option

Measured at 1920×1080 and 60 fps, in Mcycles/s:

| | Battle | Scrolling |
|---|---:|---:|
| Widescreen at 60 fps only | 271 | 614 |
| Plus HD text | 339 | 717 |
| Plus HD text, smooth fog, zoom and FSR | 441 | 992 |

FSR uses almost no CPU, but it accounts for most of the GPU load: 15%, compared with 3% for everything else. Zooming out costs more CPU because the game has to draw a larger area.

## Renderers

Measured at 1920×1080 on a 4K screen, at 60 fps with the Sharp filter, in Mcycles/s:

| | Menu | Battle | Scrolling |
|---|---:|---:|---:|
| Direct3D 11 | 40 | 262 | 590 |
| Direct3D 10.1 | 38 | 282 | 625 |
| Direct3D 12 | 48 | 277 | 550 |
| OpenGL | 45 | 312 | 632 |
| Vulkan | 54 | 311 | 631 |
| Software | 153 | 490 | 1950–2360 |

Results vary by about 5% between runs, or 10% for the software renderer while scrolling. These numbers are from an AMD graphics card. NVIDIA and Intel cards haven't been tested.

## Running the benchmarks

The scripts run the real game and take control of your mouse and screen while they work.

```bash
cd tools/test
python compare.py <folder with cnc-ddraw's ddraw.dll and ddraw.ini> 2   # compare with cnc-ddraw
python perf.py --dlls <folder with an older build> Enhancements.HDText=1 # compare two builds
python profile.py scroll Enhancements.HDText=1                           # profile the game
```
