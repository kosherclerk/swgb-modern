# Building and testing

## Building

Requirements: [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (i686 target), the Vulkan SDK (for SPIR-V shaders; optional), the .NET 10 SDK, and Git Bash.

```bash
./build.sh            # ddraw.dll + dsound.dll -> build/out
./package.sh 1.0.0    # launcher with embedded DLLs -> dist/SWGBModern.exe
```

## Testing

```bash
python tools/test/run.py quick   # about 20 s, without the game
python tools/test/run.py all     # also in the real game, about 15 minutes; takes over mouse and screen
```

`quick` drives the built `ddraw.dll` with a small stand-in game whose correct picture is known (random maps, fog, scrolling, texts, panels, text partly covered by something) and feeds damaged data to the sprite reader. It also runs the mod manager on a made-up game folder. `all` adds camera evenness, smooth fog while scrolling, HD text in the Databank, technology tree and scores, the score at every zoom level, all six renderers compared pixel by pixel and their processor use in the menu, partial updates against a complete redraw, windowed mode, a changed desktop resolution, closing during the intro, settings out of range, the arrow keys, the mouse lock (pushed towards the second monitor if there is one) and a clean exit. The game is expected in `../Game` or the folder in `SWGB_GAME`; its files are put back afterwards. `tools/test/vkcheck.sh` runs the Vulkan renderer under the Vulkan SDK's validation layer. `tools/test/perf.py` measures CPU use, `tools/test/look.py` takes screenshots of chosen scenes, and `tools/crashinfo.py` reads a crash dump.

`tools/sigfind.py` locates engine patch sites in other builds of the game executable using masked byte signatures.

`tools/test/compare.py <folder>` measures the mod against another `ddraw.dll`, such as cnc-ddraw's; see [Performance.md](Performance.md).
