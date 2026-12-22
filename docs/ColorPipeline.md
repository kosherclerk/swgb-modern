# Colour pipeline of Galactic Battlegrounds (Genie engine)

Findings from the Clone Campaigns 1.1 executable, its data files and indexed frame
dumps (`[Debug] DumpFrameSeconds=1` writes the engine's exact 8-bit frame and palette
to `Game\SWGBModern_frame.bmp`).

## 1. How sprites and palettes are decoded

- All graphics are **SLP** sprites: per-row run-length commands that write 8-bit
  palette indices. Special commands mark pixels as transparent (skip), **player colour**
  (an offset added to the owning player's base index), **shadow** and **outline**
  (shown in player colour when a unit is behind a building).
- There is **no true colour anywhere in the game**: everything is composed into an
  8-bit back buffer and shown with one 256-entry palette.
- Palettes are JASC `.pal` text resources in `INTERFAC.DRS` / `interfac_x1.drs`
  (34 of them, IDs 50500-50589 and 53016-53237).
- **In game, one palette is used for everything:** `INTERFAC.DRS` palette **50500**.
  The frame dump matched it in 256 of 256 entries. Each menu screen loads its own
  palette (the `palette_file` line of its `.sin` screen description), and the game
  switches palettes when changing screens.

## 2. Is palette reconstruction correct in SWGB Modern?

Yes.

- The game creates its palette with `DDPCAPS_8BIT | DDPCAPS_ALLOW256` (logged as
  `CreatePalette flags=00000044`). All 256 entries are the game's own; no Windows
  system colours are reserved.
- SWGB Modern stores `SetEntries` values unchanged (8 bits per channel). Each renderer
  maps index to colour in a shader from the same table.
- The renderer test compares each renderer's screen with the engine's own 8-bit frame
  (expanded through its palette). All six renderers are **pixel-exact** with the
  Nearest filter.
- So no colour noise or dithering is added between the engine's buffer and the screen.

## 3. Palettes for terrain, units, shadows, player colours and interface

| Element | Source of colour | Notes |
|---|---|---|
| Terrain | palette 50500 | 97x49 tile SLPs in `TERRAIN.DRS` / `terrain_x1.drs`. Hills are shaded by the engine (see 4b). |
| Units, buildings | palette 50500 | `GRAPHICS.DRS` / `graphics_x1.drs` |
| Player colours | ranges inside palette 50500 | player-colour pixels store an offset and the engine adds the player's base index |
| Unit and tree shadows | `Data\SHADOW.COL` | a 256-entry index remap: every colour maps to a darker palette colour. Smooth, **no dithering**. |
| In-game interface | palette 50500 | the panel art itself contains ordered dithering |
| Menus | one palette per screen (`.sin` `palette_file`) | |
| Fog of war, map edge | `Data\PatternMasks.dat`, `BlkEdge.Dat`, `TileEdge.Dat` and a stipple pattern | drawn as **black pixels in a checkerboard** |
| Terrain blending and lighting | `blendomatic.dat`, `lightMaps.dat`, `FilterMaps.dat`, `LoQMaps.dat`, `VIEW_ICM.DAT` | light and blend values are computed and mapped back to the nearest palette colour (`VIEW_ICM.DAT` is an inverse colour map, RGB to palette index) |

## 4. Where the visible noise comes from

Measured on a live frame (1920x1080): **3.2 %** of pixels lie in 2x2 checkerboard cells.
**51 %** of those cells pair palette index 0 (black) with a terrain colour.

| Artifact | Origin | Evidence |
|---|---|---|
| a. Fog of war and the explored-map edge look like a black-and-white mesh | **Engine.** The fog is a black stipple pattern drawn over the terrain. The routine at `0x651780` (the `THIS_COD` blitter section) loads the pattern registers `0x7a4060-0x7a407c`. | The top checkerboard pairs are all index 0 plus a terrain colour. EF's "Alternative Fog of War" hooks only this routine, which swaps the pattern. |
| b. Grain and speckle inside terrain | **Original art.** The textures were quantised to the 256-colour palette with dithering. Hills add a second quantisation through `VIEW_ICM.DAT`. | The original terrain SLPs already contain 0.4-7.5 % checkerboard cells (for example `TERRAIN.DRS` 15002: 7.5 %) |
| c. Dither in panels, buttons and menu backgrounds | **Original art** | Present in the interface SLPs |
| d. Unit and building sprites | **Original art**, mostly clean | Low checkerboard rate |
| e. Shadows | Engine lookup table, smooth | No dither found |
| f. DirectDraw palette conversion | **Not a source** in SWGB Modern | Pixel-exact test. (Windows' own 8-to-32-bit DirectDraw emulation can show wrong palettes after Alt+Tab, but it does not dither.) |

![Checkerboard cells (magenta) in a live frame](img/checkerboard-map.png)

![Zoom: fog stipple, smooth shadow, grainy terrain art](img/fog-terrain-zoom.png)

## 5. What the mod does about it

- **Fog of war:** `SmoothFog=1` replaces the stipple with even darkening (section 7).
- **Dithering in the art (b, c):** left alone. The xBR filter recognises such patterns
  and does not turn them into shapes.
- **Shadows** are smooth already. Hill shading would need the mod to draw the terrain itself.

## 6. Can the engine's palette be expanded (or the engine made true-colour)?

**About AoE2 DE.** SWGB runs on the Genie engine of *Age of Empires II: The Age of Kings*. AoE2 DE is not an upgraded Genie: it is a new engine with new 32-bit 4K art, so neither its code nor its art can be reused for SWGB. Anything "DE-like" for SWGB has to be built from SWGB's own engine and art.

**Why a bigger palette alone gives nothing.** Every sprite is stored as 8-bit palette indices (about 100,000 unit/building frames, 438 Mpx in `graphics*.drs`; 3,562 terrain frames; 8,811 interface frames). A 16-bit or 32-bit palette would map the same indices to the same colours. Colours that do not exist in the art cannot appear unless something *computes* new colours: fog, shadows, lighting and blending, or new art.

**What drawing involves.** All drawing happens in a small number of places:
- two C++ drawers: sprites (SLP) around `0x5430xx`, and terrain tiles around `0x60e000-0x60f4xx`;
- 11 hand-written assembly helpers in the `THIS_COD` section (48 KB), called from 59 sites: pattern setup, fills, blits;
- GDI text (already hooked for HD text).

The engine writes bytes directly into 8-bit surfaces. Those surfaces are ours (SWGB Modern emulates DirectDraw), but the writers assume one byte per pixel.

| Approach | What it means | Effort | Result |
|---|---|---|---|
| A. Convert the engine to 32-bit | Rewrite all the blitters and drawers for 4-byte pixels, plus the shadow/lighting/fog tables, minimap, palette effects and text | Very large (weeks of reverse engineering); high risk to stability and multiplayer sync | By itself, the same colours as now; only fog, shadows and lighting become smooth |
| B. 32-bit effects layer | Hook the fog, shadow and terrain-light drawing to record *how much* to darken or light each pixel in a side plane (like the HD text tags) instead of writing stipple or table colours; the presenter applies smooth RGB darkening | Medium | Smooth fog, shadows and hill lighting in true colour; engine logic untouched |
| C. HD sprite layer | Hook the sprite and terrain drawers to tag pixels with *sprite, frame, player, position* (the HD-text mechanism generalised). The presenter replaces tagged pixels with true-colour high-resolution versions made offline (AI upscale + de-dither, player colour from masks) | Large: engine hooks are medium, but the assets are big (about 100k frames; 4x upscale ~7 Gpx, likely 1-3 GB even compressed) | "DE-like" sharp true-colour units, buildings and terrain, while the engine stays 8-bit internally (multiplayer-safe) |

Smooth fog came first and turned out not to need 32 bits (section 7). True-colour shadows and hill lighting would need B, and C would build on its hooks.

## 7. Implementation status

### Fog: done, inside the 8-bit frame
`[Enhancements] SmoothFog`, `FogBrightness=73` (the brightness at which a 50% black checkerboard is perceived), in `src/ddraw/effects.cpp`:
- The engine draws fogged sprites and terrain through its masked blitter (`0x651bc0` in Clone Campaigns, `0x64ebc0` in the base game) with a black checkerboard pattern. The blitter is wrapped.
- One pass into a scratch buffer finds which pixels the sprite covers. The real draw then keeps all of its pixels, and those are darkened through a table: each colour becomes the palette colour nearest to it at the fog brightness.
- Since the result is an ordinary 8-bit frame, scrolling, partial redraws and all renderers work unchanged.

An earlier version did this in the presenter with a per-pixel shade plane; it was replaced.

### C. HD sprite layer: engine entry points found
- Sprite drawer: `0x5430c0` (thiscall on the sprite object, `ret 0x14`: draw area, x, y, frame, flags; 92 call sites). The object holds the SLP data pointer (`+0x0c`), the loaded flag (`+0x14`) and the frame count (`+0x18`). Frame *n*'s header is at SLP + 32·(n+1). Draw modes come from the global `0x77fa60`: bit 2 is the fog stipple, bit 3 is the colour-tint pattern.
- Second sprite entry: `0x543270` (2 call sites). Terrain tiles go through the terrain drawer (`0x60e000-0x60f4xx`), which calls the same blitter `0x651bc0`.
- Plan:
  1. Hook these to record each draw (SLP resource id via the resource-getter hook, frame, x/y, mirroring, player colour table, mode).
  2. Write an *object tag* per covered pixel into a plane beside the surface, using the SLP frame's own coverage. Later draws overwrite earlier ones, so occlusion is exact.
  3. The presenter replaces tagged pixels with the matching HD frame (true colour, 4x, player colour from a mask channel), sampled at output resolution.
- Assets: about 100k unit/building frames and 3,562 terrain frames. They would be produced offline (AI upscale + de-dither) and shipped as optional packs, most likely by category (terrain, buildings, units).

### C. Terrain: engine path and assets
- Map renderer `0x60dbb0` calls the per-tile terrain drawer **`0x60fe60`** (thiscall on the map view, 9 arguments; arguments 5 and 6 are the tile's map x/y) once per visible tile (`0x60e4e2`).
- `0x60fe60` looks at the neighbouring terrain types (offset table `0x69b794`) for blending. It picks the tile frame through `0x611b20(terrain, 0, x, y)`, draws blends with `0x60a320` / `0x60a4d0` (blendomatic), and dispatches to 12 tile blitters (`0x612b20 ... 0x613b10`) by slope shape and lighting mode.
- The loader (`0x609ab9-0x609e36`) stores the terrain tables in the view object: FilterMaps (17 slope shapes) at `+0x3f0`, LightMaps at `+0x478`, PatternMasks at `+0x4c0`, blendomatic at `+0x5e4`.
- **Assets:** every terrain SLP is an n x n grid (n = 10, 6 or 3) of 97x49 tiles cut from **one seamless isometric texture**. Tile (i, j) uses frame j*n + i, and map axis i runs up-right. The texture can therefore be upscaled as one image (with wrap-around context) instead of tile by tile. An upscaling test on dirt (`15001`) was done and then dropped (see below).

### Decision (2026-11-26): no AI-generated art
The project does not produce or distribute AI-upscaled art: the HD menu backgrounds and HD intro videos were removed in 1.3.0, together with the asset download. Approach C (HD sprites and terrain) needs replacement art, so it stays on hold unless art from another source becomes available. The engine findings above stay valid for render-side effects that work on the original pixels (like smooth fog).
