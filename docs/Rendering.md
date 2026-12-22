# How the picture gets on the screen

The game draws like it did in 2001: with the processor, one byte per pixel, into a picture of 800×600 to 1280×1024. It then asks DirectDraw to show that picture through a table of 256 colours. This page follows one picture from there to your monitor.

```mermaid
flowchart TD
    A["Game draws into an 8-bit surface<br>(normal memory, owned by the mod)"] --> B["Game says: show it (Flip or Blt)"]
    B --> C["Presenter thread copies the rows that changed"]
    C --> D["Graphics card: 8-bit picture + 256 colours"]
    D --> E["Pass 1: number to colour,<br>at the game's resolution"]
    E --> F["Pass 2: scale and filter,<br>at the screen's resolution"]
    G["HD text, intro videos"] --> H["Laid over the picture"]
    F --> H --> I["Window or borderless screen"]
```

## 1. DirectDraw without DirectDraw

The game loads `ddraw.dll` from its own folder, and that is the mod. It provides the part of DirectDraw 1 the engine uses. Surfaces are plain memory (DIB sections), so the engine's own drawing code and Windows' text functions write into them directly, without a graphics card in between. The monitor's mode is never changed: the game is told that it got the resolution it asked for, and the mouse position is converted both ways.

This alone removes the usual trouble of 8-bit games on current Windows: there is no colour table shared with other programs, and nothing is lost on Alt+Tab.

## 2. Only what changed

The engine shows the same picture about three times for every real change. So the presenter compares each row with the one it showed last and takes only the rows that differ, in up to eight separate parts: a unit at the top and the minimap at the bottom do not cause an upload of everything between. If nothing changed at all, nothing is drawn and the last picture stays.

The presenter is a thread of its own. The game waits only until its picture has been copied, never for the graphics card, and it is never more than one picture ahead of the screen.

## 3. Two passes on the graphics card

1. **Colours.** The 8-bit picture and the 256 colours are two small textures. A shader looks up each pixel's colour, at the game's resolution. Fading and other colour-table effects need only a new table.
2. **Scaling.** A second shader enlarges the result. It has to come second: a filter mixes colours, and mixing the *numbers* of two colours would give a third, unrelated one.

| Filter | What it does |
|---|---|
| Nearest | every pixel becomes a block; exact when the scale is a whole number |
| Sharp | the same, but blended at the edges where the scale is not whole |
| Bilinear | soft |
| Bicubic, Lanczos | smooth and crisper than bilinear |
| FSR 1 | follows edges, then sharpens |
| xBR + FSR | redraws stair-steps as lines; leaves dither patterns alone |

All of them are one source file, [`upscale.inc`](../src/ddraw/shaders/upscale.inc), compiled for each graphics interface when the mod is built. With zoom the battlefield and the command panel are drawn as two parts with their own scale, so the panel keeps its size.

## 4. The text layer

HD text is a transparent picture in the screen's resolution, drawn last. Letters are therefore as sharp as in any Windows program, whatever the game's resolution. How the mod knows where a text is, and when something covers it: [How it works](HowItWorks.md#hd-text). Intro videos use the same way.

## 5. Timing

The Direct3D and Vulkan renderers first wait until the screen can take a picture and only then copy the game's newest one, which keeps the delay after a click short. VSync avoids tearing; without it, a precise timer keeps the frame limit. Under Windows' current presentation model a borderless window can go to the screen as directly as an exclusive one, so the mod has no exclusive mode.

## The six renderers

| Renderer | Good for | Remarks |
|---|---|---|
| **Direct3D 11** | nearly everyone | first choice of *Automatic* |
| OpenGL 3.3 | when Direct3D causes trouble | second choice |
| Direct3D 12 | same picture, same cost | |
| Vulkan | same picture, same cost | |
| Direct3D 10.1 | older graphics cards | |
| Software | no usable graphics card, virtual machines, remote desktop | several cores share the work; uses Sharp in place of the smoother filters |

They differ in how they talk to the driver, not in what they show: a test compares each with the engine's own picture, pixel by pixel. What each costs is in [Performance](Performance.md#the-renderers).

AMD's 32-bit Direct3D 12 and Vulkan drivers keep one processor core busy with a thread that asks for the next frame in a loop. The mod lets that thread sleep between two questions.

## When a renderer fails

- **It cannot start:** the next one is used, in the order Direct3D 11, OpenGL, Direct3D 12, Vulkan, Direct3D 10.1, Software. A renderer you chose yourself is tried first.
- **The graphics card is reset** (driver update, crash of the driver): the renderer is made again, and tried once a second until one works. The game goes on meanwhile.
- **Showing pictures fails three times within a minute:** that renderer is left out until the game is closed.
- **The driver crashes the whole game at the start, twice in a row:** the renderer is left out for a week, or until you choose another one. A small file, `SWGBModern.start`, remembers this; deleting it forgets it.

Software is never left out, so there is always something to fall back on.

## See also

- [Colour pipeline](ColorPipeline.md): what the engine does before all this, with addresses
- [Comparison](Comparison.md): how other wrappers solve the same problem
