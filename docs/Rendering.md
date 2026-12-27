# Rendering

The game still draws the way it did in 2001. The CPU renders each frame into an 8-bit image, where every pixel is an index into a palette of 256 colors. SWGB Modern takes that image and uses a modern graphics API to scale it and display it.

```mermaid
flowchart TD
    A["Game draws an 8-bit frame in system memory"] --> B["Game calls Flip or Blt to show it"]
    B --> C["Presenter thread copies the rows that changed"]
    C --> D["Upload to the GPU: frame + palette"]
    D --> E["Pass 1: convert palette indices to colors<br>(game resolution)"]
    E --> F["Pass 2: scale and filter<br>(screen resolution)"]
    G["HD text and intro videos"] --> H["Overlay"]
    F --> H --> I["Screen"]
```

## Replacing DirectDraw

The game loads `ddraw.dll` from its own folder, so placing the mod's version there is enough to replace DirectDraw. It implements the parts of the DirectDraw 1 API that the game uses.

Surfaces are ordinary system memory, which the game and Windows' text functions can write to directly. The mod never changes your monitor's resolution. The game believes it got the mode it asked for, and the mod translates mouse coordinates between the two.

This avoids two classic problems of 8-bit games: wrong colors and crashes after Alt+Tab.

## Uploading only what changed

The game often redraws the same frame about three times before anything changes. To avoid wasted work, the mod compares each new frame with the last one and only uploads the rows that differ, in up to eight separate blocks. If nothing changed, it skips the frame.

All of this happens on a separate thread. The game only waits for its frame to be copied, not for the GPU to draw it.

## Scaling

Drawing a frame takes two shader passes:

1. **Palette lookup.** The first pass converts palette indices to colors at the game's resolution.
2. **Scaling.** The second pass scales the result to your screen.

The order matters. Filters blend neighboring pixels, and blending palette indices instead of colors would produce random colors.

| Filter | Result |
|---|---|
| Automatic | The default. Nearest when the picture is enlarged by a whole number, Sharp otherwise. |
| Nearest | Sharp square pixels, exact at whole-number scales. |
| Sharp | Like Nearest, but with blended pixel edges to look even at fractional scales. |
| Bilinear | Soft. |
| Bicubic, Lanczos | Smooth, but crisper than Bilinear. Experimental. |

All GPU renderers share the same code for Bicubic and Lanczos, found in [`upscale.inc`](../src/ddraw/shaders/upscale.inc).

When you zoom, the battlefield and the command panel are drawn separately so that the panel stays the same size. The game draws its menus and windows as part of the battlefield, so the view goes to 100% while one is open.

With zoom on, the game renders a picture large enough for the furthest zoom-out. While the zoom is moving, the game draws all of it. About 1.5 seconds after the zoom stops, the mod shrinks the game's map view to the part you can see. The game then stops drawing the hidden border, and the mod stops copying it.

## HD text

HD text is drawn on a transparent overlay at your screen's full resolution, so it stays sharp no matter what resolution the game runs at. [How it works](HowItWorks.md#hd-text) explains how the mod finds the text and handles things that cover it. Intro videos use the same overlay.

## Frame timing

To keep input lag low, the Direct3D and Vulkan renderers wait until the display is ready for a new frame before picking up the latest one from the game.

VSync prevents tearing. With VSync off, a high-resolution timer enforces the frame rate limit. There is no exclusive fullscreen mode, because borderless windows can be just as fast on current versions of Windows.

## Renderers

| Renderer | When to use it |
|---|---|
| **Direct3D 11** | The default, and the best choice for almost everyone. |
| OpenGL 3.3 | If Direct3D gives you trouble. |
| Direct3D 12 | An alternative with similar performance. |
| Vulkan | An alternative with similar performance. |
| Direct3D 10.1 | For older graphics cards. |
| Software | For virtual machines, remote desktop or broken graphics drivers. Runs on the CPU and uses the Sharp filter in place of the experimental ones. |

They all produce the same image. An automated test compares each one with the game's original frame, pixel by pixel. See [Performance](Performance.md#renderers) for how much CPU each one uses.

AMD's 32-bit Direct3D 12 and Vulkan drivers have a thread that keeps a CPU core busy while it waits for the next frame. The mod makes that thread sleep instead.

## When a renderer fails

- **It can't start.** The mod tries the next one: Direct3D 11, OpenGL, Direct3D 12, Vulkan, Direct3D 10.1, then Software. If you picked a renderer yourself, it is tried first.
- **The graphics driver resets**, for example during a driver update. The mod recreates the renderer and keeps trying until it works. The game keeps running.
- **It fails three times within a minute.** The mod stops using it until you restart the game.
- **It crashes the game on two launches in a row.** The mod avoids it for a week, or until you select a different renderer. This is stored in `SWGBModern.start` in the game folder. Delete that file to reset it.

The software renderer is never disabled, so there is always a fallback.

## See also

- [Color pipeline](ColorPipeline.md): how the engine draws its frames, including addresses
- [Comparison](Comparison.md): how other wrappers approach the same problem
