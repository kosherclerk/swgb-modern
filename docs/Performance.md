# Performance

## Compared with cnc-ddraw

| | Menu | | Battle | | Scrolling | | GPU | Memory | FPS |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| | CPU | Mcycles/s | CPU | Mcycles/s | CPU | Mcycles/s | | | |
| cnc-ddraw 7.1 | 96.8% | 3477 | 97.9% | 3426 | 98.0% | 3426 | 2.2% | 85 MB | 10 |
| cnc-ddraw, `maxgameticks=60` | 100.0% | 3479 | 34.1% | 1215 | 35.0% | 1181 | 1.9% | 86 MB | 15 |
| Mod, original look, `IdleCPU=0` | 100.0% | 3501 | 9.4% | 155 | 6.6% | 188 | 1.7% | 87 MB | 15 |
| Mod, original look | 3.1% | 58 | 4.2% | 148 | 4.0% | 175 | 1.3% | 85 MB | 16 |
| Mod, 60 fps | 1.2% | 52 | 7.3% | 221 | 9.5% | 304 | 1.5% | 85 MB | 49 |
| Mod, 60 fps, 1920×1080 widescreen | 1.6% | 53 | 9.6% | 293 | 13.1% | 565 | 2.2% | 96 MB | 53 |
| Mod, all enhancements | 2.0% | 53 | 18.2% | 482 | 34.4% | 1158 | 2.6% | 233 MB | 52 |

**Test setup:** Ryzen 5 5600, Radeon RX 9070 XT, Windows 11, 3840×2160 at 60 Hz. Every row uses the same Clone Campaigns 1.1 mission and the nearest filter, and shows the median of two runs.

**Configurations**
- **cnc-ddraw** uses its default settings, except for the scaling filter. Its default is bicubic, and it is set to nearest so that both show the same image. The second row also turns on its game speed limiter.
- **Original look** is 800×600 with the original frame rate and scrolling, and Windows' own DirectSound.
- **All enhancements** is widescreen at 60 fps with HD text, smooth fog, zoom (at 100%) and the mod's audio engine.

**Units**
- **CPU** is the share of a single core. Small values are approximate because Windows measures CPU time in steps of about 16 ms.
- **Mcycles/s** is millions of CPU cycles per second. It doesn't depend on clock speed, so it's the better number for comparisons.
- **FPS** counts how many different frames appear on screen while the camera is moving. The measurement misses a few frames, so the real number is slightly higher.

**Why is the difference so big?** While the game waits, it checks the time in a tight loop, which keeps one CPU core busy. cnc-ddraw supports hundreds of games and leaves this loop alone unless you turn on its limiter. SWGB Modern is written for this engine and can safely put the game to sleep until there is work to do. On a fast PC the game is playable either way. The main benefits are lower power use and less heat.

## Cost of each option

Measured at 1920×1080 and 60 fps, in Mcycles/s:

| | Battle | Scrolling |
|---|---:|---:|
| Widescreen at 60 fps only | 275 | 614 |
| Plus HD text | 305 | 648 |
| Plus HD text, smooth fog and zoom | 402 | 835 |
| The same, with *Scale only the interface* on a 4K screen | 566 | 1400 |

These options barely affect the GPU, which stays at about 3%. Zoom costs the most. While the zoom rests, the game draws only what you can see, but the picture it works on is still as large as the furthest zoom-out needs. HD text and smooth fog cost very little.

## Renderers

Measured at 1920×1080 on a 4K screen, at 60 fps in Mcycles/s:

| | Menu | Battle | Scrolling |
|---|---:|---:|---:|
| Direct3D 11 | 37 | 270 | 609 |
| Direct3D 10.1 | 36 | 277 | 615 |
| Direct3D 12 | 45 | 317 | 559 |
| OpenGL | 40 | 304 | 625 |
| Vulkan | 51 | 309 | 620 |
| Software | 130 | 471 | 2166 |

Results vary by about 5% between runs, or 10% for the software renderer while scrolling. These numbers are from an AMD graphics card. NVIDIA and Intel cards haven't been tested.

## Running the benchmarks

The scripts run the real game and take control of your mouse and screen while they work.

```bash
cd tools/test
python compare.py <folder with cnc-ddraw's ddraw.dll and ddraw.ini> 2   # compare with cnc-ddraw
python perf.py --dlls <folder with an older build> Enhancements.HDText=1 # compare two builds
python profile.py scroll Enhancements.HDText=1                           # profile the game
```
