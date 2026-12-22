"""Only the parts of the picture that changed go to the graphics card. In every
renderer, with and without zoom: after scrolling, the paused battle must look the
same as after a complete redraw (which saving the settings causes).
usage: partial.py [folder with DLLs] [renderers...]"""
import os
import sys
import time

from gamelib import GAME, SH, SW, Session, grab, ini_with, key, move, wheel

args = sys.argv[1:]
dlls = args.pop(0) if args and os.path.isdir(args[0]) else None
failed = 0
for name in args or ['d3d11', 'd3d12', 'vulkan', 'd3d10', 'opengl', 'software']:
    with Session(dlls=dlls, Display__Renderer=name, Enhancements__HDText=1, Enhancements__SmoothFog=1, Zoom__Enabled=1, Fixes__PauseOnFocusLoss=0) as s:
        s.campaign()
        ini = os.path.join(GAME, 'SWGBModern.ini')
        for n, zoom in enumerate((0, 4)):
            move(SW // 2, SH // 2)
            for _ in range(zoom): wheel(-1); time.sleep(.2)
            for x, y in ((SW - 1, SH // 2), (SW // 2, 0)):
                move(x, y); time.sleep(.5)
            move(SW // 2, SH // 2 - 100); time.sleep(1.5)
            key(0x72); time.sleep(.8)                    # F3: paused, nothing moves
            a = grab()
            seen = s.log().count('settings reloaded')
            text = ini_with(open(ini, encoding='utf-8').read(), {'Display.MaxFPS': 200 + n})
            open(ini, 'w', encoding='utf-8').write(text)
            for _ in range(40):
                if s.log().count('settings reloaded') > seen: break
                time.sleep(.1)
            time.sleep(.6)
            b = grab()
            key(0x72); time.sleep(.3)
            # not the mission's dialogue at the top, which goes on by the clock
            top, end = SH // 50 * SW * 4, SH // 12 * SW * 4
            bad = sum(a.data[i:i + 3] != b.data[i:i + 3] for i in range(0, len(a.data), 4 * 7) if not top <= i < end)
            reloaded = s.log().count('settings reloaded') > seen
            ok = bad == 0 and reloaded and s.alive()
            failed += not ok
            if bad: a.save('partial_%s_%d_a.png' % (name, zoom)); b.save('partial_%s_%d_b.png' % (name, zoom))
            elif name in ('software', 'vulkan', 'd3d12'): b.save('partial_%s_%d.png' % (name, zoom))
            print('%-5s %-9s zoom %d: %d of %d checked pixels differ from a complete redraw%s' % ('ok' if ok else 'FAIL', name, zoom, bad, len(a.data) // 28, '' if reloaded else ' (the settings were not read)'), flush=True)
sys.exit(1 if failed else 0)
