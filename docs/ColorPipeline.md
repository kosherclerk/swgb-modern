# Color pipeline

These are reverse engineering notes on how Galactic Battlegrounds (Genie engine) draws its graphics. They are based on the Clone Campaigns 1.1 executable, its data files and dumps of the game's 8-bit frames.

To make your own dumps, set `DumpFrameSeconds=1` in the `[Debug]` section. This saves the exact 8-bit frame and palette to `Game\SWGBModern_frame.bmp`.

## Sprites and palettes

- All graphics are stored as **SLP** sprites. Each row is run-length encoded and contains 8-bit palette indices. Special commands mark pixels as transparent, **player color** (an offset added to the player's base index), **shadow** or **outline** (drawn in the player's color when a unit is behind a building).
- **The game never uses true color.** Everything is drawn into an 8-bit back buffer and displayed with a single 256-color palette.
- Palettes are JASC `.pal` text resources in `INTERFAC.DRS` and `interfac_x1.drs`. There are 34 of them, with IDs 50500–50589 and 53016–53237.
- **In a match, everything uses palette 50500** from `INTERFAC.DRS`. All 256 entries in the frame dump matched it. Each menu screen has its own palette, set by the `palette_file` line in its `.sin` file.

### What uses which palette

| Element | Color source | Notes |
|---|---|---|
| Terrain | Palette 50500 | 97×49 tile SLPs in `TERRAIN.DRS` and `terrain_x1.drs`. The engine shades hills. |
| Units and buildings | Palette 50500 | `GRAPHICS.DRS` and `graphics_x1.drs` |
| Player colors | Ranges within palette 50500 | Pixels store an offset, and the engine adds the player's base index |
| Unit and tree shadows | `Data\SHADOW.COL` | A 256-entry table that maps each color to a darker one. Smooth, **no dithering**. |
| In-game interface | Palette 50500 | The panel art contains ordered dithering |
| Menus | One palette per screen | Set by `palette_file` in the `.sin` file |
| Fog of war and map edges | `Data\PatternMasks.dat`, `BlkEdge.Dat`, `TileEdge.Dat` and a stipple pattern | Drawn as **black pixels in a checkerboard** |
| Terrain blending and lighting | `blendomatic.dat`, `lightMaps.dat`, `FilterMaps.dat`, `LoQMaps.dat`, `VIEW_ICM.DAT` | Results are mapped back to the nearest palette color. `VIEW_ICM.DAT` is an inverse color map (RGB to palette index). |

## Is the mod's color output accurate?

Yes. With the Nearest filter, all six renderers match the game's own frame exactly. An automated test checks this pixel by pixel.

- The game creates its palette with `DDPCAPS_8BIT | DDPCAPS_ALLOW256` (logged as `CreatePalette flags=00000044`), so all 256 entries belong to the game and none are reserved for Windows.
- The mod stores the palette unchanged, and each renderer looks up colors from the same table in a shader. This adds no noise or dithering.

## Where the visible noise comes from

In a 1920×1080 frame, **3.2%** of pixels are part of a 2×2 checkerboard. In **51%** of those checkerboards, one of the two colors is black (index 0) and the other is a terrain color, which means they are fog.

| What you see | Cause | Evidence |
|---|---|---|
| Mesh pattern in the fog and at the edge of the explored map | **Engine.** Fog is a black stipple pattern drawn over the terrain. The routine at `0x651780` (in the `THIS_COD` blitter section) loads the pattern registers `0x7a4060-0x7a407c`. | The most common checkerboard pairs are all black plus a terrain color. EF's "Alternative Fog of War" hooks only this routine to swap the pattern. |
| Grain in the terrain | **Original art.** The textures were dithered when they were reduced to 256 colors. On hills, `VIEW_ICM.DAT` reduces the colors a second time. | 0.4–7.5% of the cells in the original terrain SLPs are checkerboards (7.5% in `TERRAIN.DRS` 15002) |
| Dithering in panels, buttons and menu backgrounds | **Original art** | Present in the interface SLPs |
| Units and buildings | **Original art**, mostly clean | Few checkerboards |
| Shadows | Smooth lookup table in the engine | No dithering found |
| DirectDraw palette conversion | **Not a source of noise** in SWGB Modern | Confirmed by the pixel test. Windows' own 8-bit emulation can show the wrong palette after Alt+Tab, but it doesn't dither either. |

![Checkerboard cells (magenta) in a live frame](img/checkerboard-map.jpg)

![Close-up of the fog stipple, a smooth shadow and grainy terrain art](img/fog-terrain-zoom.png)

SWGB Modern replaces the fog pattern when `SmoothFog=1` (see below). It leaves dithering in the art alone. The xBR filter recognizes these patterns and doesn't try to turn them into shapes.

## Smooth fog

The options are `SmoothFog` and `FogBrightness` in `[Enhancements]`, and the code is in `src/ddraw/effects.cpp`. The default brightness of 73 matches how bright a 50% black checkerboard looks to the eye.

- The engine draws fogged sprites and terrain through its masked blitter with a black checkerboard pattern. The blitter is at `0x651bc0` in Clone Campaigns and `0x64ebc0` in the base game. The mod wraps this function.
- It first draws the sprite to a scratch buffer to find out which pixels it covers. It then draws the sprite normally with all its pixels, and darkens them with a lookup table that maps each color to the nearest palette color at the fog brightness.
- The result is still an ordinary 8-bit frame, so scrolling, partial redraws and all renderers work without changes.

## Could the game use more than 256 colors?

**A larger palette wouldn't help on its own.** Every sprite is stored as 8-bit indices: about 100,000 unit and building frames (438 megapixels in `graphics*.drs`), 3,562 terrain frames and 8,811 interface frames. With a 16-bit or 32-bit palette, the same indices would still produce the same colors. New colors can only come from new art or from effects that calculate them, such as fog, shadows, lighting and blending.

**Age of Empires II: Definitive Edition can't be used as a source.** Galactic Battlegrounds shares its engine with *Age of Empires II: The Age of Kings*. The Definitive Edition uses a new engine and new 32-bit 4K art, so neither its code nor its art can be reused here.

**All drawing happens in a few places:**

- two C++ drawing functions, one for sprites (around `0x5430xx`) and one for terrain tiles (around `0x60e000-0x60f4xx`)
- 11 hand-written assembly functions in the `THIS_COD` section (48 KB), called from 59 places, for pattern setup, fills and blits
- GDI text, which the mod already hooks for HD text

They write directly to 8-bit surfaces. The mod controls those surfaces, but this code assumes one byte per pixel.

There are three possible approaches:

| Approach | What it involves | Effort | Result |
|---|---|---|---|
| **A. Convert the engine to 32-bit** | Rewrite every blitter and drawing function for 4-byte pixels, along with the shadow, lighting and fog tables, minimap, palette effects and text | Very large (weeks of reverse engineering), with a high risk of crashes and multiplayer sync problems | The same colors as now. Only fog, shadows and lighting would become smoother. |
| **B. 32-bit effects layer** | Hook fog, shadow and terrain lighting to record *how much* to darken or lighten each pixel, and apply it in RGB when presenting the frame | Medium | Smooth fog, shadows and hill lighting in true color, with the game logic unchanged |
| **C. HD sprite layer** | Hook the sprite and terrain drawing functions to tag each pixel with its *sprite, frame, player and position*, as HD text does. Tagged pixels are then replaced with true-color, high-resolution versions. | Large. The hooks are a medium-sized job, but the art is huge: about 100,000 frames, or 7 gigapixels at 4x, likely 1–3 GB compressed. | Sharp true-color units, buildings and terrain. The engine stays 8-bit, so multiplayer is safe. |

Smooth fog turned out not to need 32-bit color. True-color shadows and hill lighting would need approach B, and approach C could build on its hooks.

**Approach C is on hold.** It needs replacement art, and this project doesn't create or distribute AI-upscaled art. The findings below remain useful for effects that work with the original pixels.

## Notes for an HD sprite layer

### Sprites

- **Sprite drawing function:** `0x5430c0` (thiscall on the sprite object, `ret 0x14`; arguments: draw area, x, y, frame, flags; 92 call sites). The object holds the SLP data pointer (`+0x0c`), loaded flag (`+0x14`) and frame count (`+0x18`). The header for frame *n* is at SLP + 32·(n+1). The global at `0x77fa60` sets the draw mode: bit 2 is the fog stipple and bit 3 is the color tint pattern.
- **Second entry point:** `0x543270` (2 call sites).
- **Terrain** goes through its own function (`0x60e000-0x60f4xx`), which calls the same blitter, `0x651bc0`.

The plan would be to:

1. Hook these functions and record each draw: SLP resource ID (through the resource getter hook), frame, x/y, mirroring, player color table and mode.
2. Write an *object tag* for each covered pixel to a plane next to the surface, using the sprite's own mask. Later draws overwrite earlier ones, so overlapping sprites are handled correctly.
3. When presenting the frame, replace tagged pixels with the matching HD frame (true color, 4x, with player color from a mask channel), sampled at the output resolution.

The art would be created offline and shipped as optional packs, most likely split into terrain, buildings and units.

### Terrain

- The map renderer at `0x60dbb0` calls the tile drawing function at **`0x60fe60`** once per visible tile (from `0x60e4e2`). It is a thiscall on the map view with 9 arguments. Arguments 5 and 6 are the tile's map x and y.
- `0x60fe60` checks the neighboring terrain types (offset table at `0x69b794`) for blending. It selects the tile frame with `0x611b20(terrain, 0, x, y)`, draws blends with `0x60a320` and `0x60a4d0` (blendomatic), and calls one of 12 tile blitters (`0x612b20 ... 0x613b10`) depending on slope and lighting mode.
- The loader (`0x609ab9-0x609e36`) stores the terrain tables in the view object: FilterMaps (17 slope shapes) at `+0x3f0`, LightMaps at `+0x478`, PatternMasks at `+0x4c0` and blendomatic at `+0x5e4`.
- Every terrain SLP is an n×n grid (n = 10, 6 or 3) of 97×49 tiles cut from **one seamless isometric texture**. Tile (i, j) uses frame j*n + i, and map axis i runs toward the upper right. This means the texture could be upscaled as a single wrapping image instead of tile by tile.
