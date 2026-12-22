# How it works

## Rendering

`ddraw.dll` emulates the DirectDraw 1 API the Genie engine uses, with 8-bit surfaces in system memory. A presenter thread uploads each frame and its palette to the GPU, resolves the palette, and scales it in a shader. It also hooks the window and input APIs so the game always sees its own resolution.

Upscaling filters are one shader source (`src/ddraw/shaders/upscale.inc`) shared by all GPU renderers and compiled at build time. FSR 1 (edge-adaptive upscale and sharpening) and xBR run in a single pass; xBR leaves dither patterns such as the fog's checkerboard alone. The Software renderer uses Sharp for the experimental filters.

## Engine patches

Engine patches are applied **in memory** and only to executables identified byte-for-byte: Clone Campaigns 1.1 and the base game. Widescreen works through a hook on the engine's resource loader. It rewrites the interface layout table and generates wider panel art at runtime, so nothing is written to the game's data files.

The stretched panel is widened along the plainest connected vertical path through the info panel (found by dynamic programming over colour differences), so no ornament is repeated or cut.

Smooth camera: the edge and arrow-key scroll routines rounded the distance down to half a tile and only moved when that much time had passed; instead the view moves the same whole number of pixels on every displayed frame. The view offset steps by 2 px (the period of the fog checkerboard; 1 px with smooth fog) instead of the engine's 8 px, and the ground's slope no longer lifts the view while it scrolls.

Smooth fog wraps the engine's sprite blitter: fogged sprites and terrain tiles are drawn with all their pixels and then darkened through a palette lookup table instead of the black checkerboard.

Multiplayer: every computer runs the same simulation, so nothing here may change its steps. The faster world update of `GameFPS` only applies to single player: in a network game the engine's communication layer sets each step and the 50 ms limit is never reached (`0x61e906` in Clone Campaigns).

## HD text

HD text hooks `TextOutA` and `DrawTextA`/`DrawTextExA`. The game's own call runs unchanged; around it the mod notes the pixels it wrote, the pixels underneath and the lines GDI drew (hooks on `ExtTextOutW/A`: string, start, character advances, font, colour). On the way to the screen those pixels are put back to the background, and the presenter redraws the lines with the font scaled to the output resolution in an overlay. The rule for showing one: a text is redrawn only where the game's buffer still holds exactly what its draw left there. Everything else is shown as the game drew it, so whatever covers a text (cursor, fog, menus) hides that part. Scores, chat and messages are drawn into small surfaces and copied from there; the text records follow those copies. The same layer keeps interface text unscaled over the zoomed battlefield.

## Alternative text rendering

The other way to draw text (`src/ddraw/textsmooth.cpp`) uses the same hooks, but writes smoothed letters into the game's own picture in place of the original ones. From then on they are ordinary pixels, so nothing is tracked. The letters keep the positions and widths of the game's, so lines break in the same places. Windows renders them with ClearType, because plain smoothing leaves small Arial sizes unsmoothed; the three colour channels are averaged to grey and every edge pixel becomes the nearest of the game's 256 colours to the mix of text and background.

Two cases need care:

- The game draws many texts again over themselves in every frame. Mixed again each time, soft edges would turn hard, so the picture under the latest texts is remembered and used while the text is still there.
- Scores and messages are drawn into small pictures with a transparent colour. An edge mixed with that colour would show as a rim, so over it the game's own letter shape is used. The scores are drawn before the game sets that colour; until the first copy the colour the picture is filled with counts as transparent.

## Audio and launcher

`dsound.dll` implements DirectSound buffers on top of a WASAPI mixer.

The launcher is a self-contained .NET 10 WPF app that embeds both DLLs.

## See also

- [ColorPipeline.md](ColorPipeline.md): palettes, sprites, terrain and fog in the engine, with addresses
- [ExpandingFronts.md](ExpandingFronts.md): how Expanding Fronts is built and what the mod does under it
