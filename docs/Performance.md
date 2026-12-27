# Performance

## Compared with cnc-ddraw

| | Menu | | Battle | | Scrolling | | GPU | Memory | FPS |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| | CPU | Mcycles/s | CPU | Mcycles/s | CPU | Mcycles/s | | | |
| cnc-ddraw 7.1 | 100.0% | 3481 | 98.9% | 3428 | 97.7% | 3422 | 2.2% | 85 MB | 9 |
| cnc-ddraw, `maxgameticks=60` | 99.2% | 3481 | 35.4% | 1254 | 33.6% | 1256 | 2.0% | 85 MB | 15 |
| Mod, original look, `IdleCPU=0` | 100.0% | 3498 | 1.0% | 143 | 4.3% | 187 | 1.2% | 87 MB | 16 |
| Mod, original look | 3.1% | 57 | 5.7% | 144 | 5.6% | 191 | 1.4% | 87 MB | 16 |
| Mod, 60 fps | 1.6% | 53 | 5.2% | 211 | 9.6% | 310 | 1.5% | 87 MB | 50 |
| Mod, 60 fps, 1920×1080 widescreen | 2.3% | 53 | 9.4% | 278 | 16.6% | 547 | 2.0% | 97 MB | 53 |
| Mod, all enhancements | 0.8% | 55 | 11.5% | 369 | 20.9% | 663 | 2.7% | 231 MB | 52 |

**Test setup:** Ryzen 5 5600, Radeon RX 9070 XT, Windows 11, 3840×2160 at 60 Hz. Every row uses the same Clone Campaigns 1.1 mission and the nearest filter, and shows the median of three runs.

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
| The same, with smaller units (*Units on the map*) on a 4K screen | 566 | 1400 |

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
py -3.15 compare.py <folder with cnc-ddraw's ddraw.dll and ddraw.ini> 3   # compare with cnc-ddraw
py -3.15 perf.py --dlls <folder with an older build> Enhancements.HDText=1 # compare two builds
py -3.15 profile.py scroll Enhancements.HDText=1                           # profile the game
```
