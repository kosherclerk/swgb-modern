"""The hint at the bottom left ("Click a worker to collect carbon...") stays when the zoom comes to
rest. The game draws a smaller part of the battlefield from then on, and once lost what was under the
mouse for a moment. usage: hint.py [program] [HD text 0|1] [folder with an older build's DLLs]"""
import sys
from gamelib import *

exe = program()
hd = int(sys.argv[1]) if len(sys.argv) > 1 else 1
dlls = sys.argv[2] if len(sys.argv) > 2 else None
K = SH / 1080


def at(x, y): return int(x * K), int(y * K)


def light():
    p = grab(0, int(796 * K), int(420 * K), int(34 * K))
    return sum(1 for y in range(0, p.h, 2) for x in range(0, p.w, 2) if min(p.at(x, y)) > 200)


bad = 0
with Session(exe=exe, dlls=dlls, Zoom__Enabled=1, Enhancements__HDText=hd) as s:
    s.campaign(); key(0x72); time.sleep(.5)                     # F3: nothing moves by itself
    for step in (-1, -1, 1):
        move(*at(960, 60)); time.sleep(.6)                      # over the carbon
        wheel(step); time.sleep(.9)
        row, end = [], time.time() + 1.5                        # the smaller part comes 1.5 s after the wheel
        if step < 0: grab().save('hint.png')
        while time.time() < end: row.append(light()); time.sleep(.02)
        move(*at(960, 1000)); time.sleep(.5); none = light()    # over the panel: no hint
        there, stays = max(row) > none + 60, min(row) > max(row) * .9
        bad += not (there and stays)
        print('%s zoom step %+d: %d to %d light pixels in %d pictures, %d without a hint' % ('ok  ' if there and stays else 'FAIL', step, min(row), max(row), len(row), none))
sys.exit(1 if bad else 0)
