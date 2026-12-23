---
name: verify
description: Check a change to SWGB Modern in the real game, with screenshots or a short script. Use after changing the DLLs, when reproducing a reported bug, or when writing a new game test.
---

# Verify in the real game

This needs Windows, the test game in `../Game` (or `SWGB_GAME`) and a free
screen. Tell the user that the mouse and screen will be taken over.

Build first and check the exit code. Then use the narrowest check that shows
the changed behaviour:

- One test from `tools/test`; `run.py` lists them with their arguments. `fog.py`
  and `hdtext.py` take a folder of other DLLs to compare with an older build.
- `look.py <tag> [Section.Key=value ...] [--do fog,tip,score,zoom,f10,chat]` for
  screenshots of common situations.
- A script of your own built on `gamelib.Session`. Run it from `tools/test`. It
  installs the DLLs and settings, and puts the game folder back afterwards.

With `SWGB_BACKGROUND=1` a script or test runs beside the visible screen and
leaves the mouse alone (Direct3D 11 only, not for focus or mouse lock).

Pictures go to `%TEMP%\swgbm-test`. Open them; do not judge from numbers alone.
Also try a case that should not change, such as the same view with the option off.

## Finding your way in the game

`s.menu(x, y)` clicks in 800x600 menu coordinates:

| Where | Click |
|---|---|
| Main menu: Databank | 90,249 |
| After `s.player()`: standard game | 600,228 |
| Its setup screen: start | 119,566 |
| Its setup screen: technology tree | 293,517 |

After starting, wait with `s.wait_log(r'game (?!800x600)\d+x\d+ ->', 25)`.
`s.campaign()` loads a mission that always has the same map; use it when two
runs must match, because the standard game's map is random.

- F2 technology tree, F3 pause, F4 scores, H command centre.
- Enter, `text('FORCEEXPLORE')`, Enter explores the map, with fog all around.
- Rest the pointer at `(SW*.45, SH*.93)`. Closer to an edge the view scrolls.

## Comparing pictures

Units and water move, so pause before comparing. To redraw the same view from
scratch, pause, then open and close the technology tree (F2, Esc). Single lines
one pixel wide between ground tiles differ in the original game too.
