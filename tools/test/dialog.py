"""HD text in the objectives window at the start of a mission: while zooming, a
button's label must stay in its button, and moving the cursor over the OK button
must not take its letters apart.
usage: dialog.py [folder with another build's DLLs]"""
import glob
import os
import sys
import time

from gamelib import GAME, Session, grab, move, wheel

failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print('%-4s %s' % ('ok' if ok else 'FAIL', what))


def offset(pic):
    """how far the label is from the middle of the Objectives button, in button heights"""
    white = [[x for x in range(pic.w) if min(pic.data[(y * pic.w + x) * 4:(y * pic.w + x) * 4 + 3]) > 235] for y in range(pic.h)]
    rows = [y for y, r in enumerate(white) if len(r) > pic.w * .5]          # the frame's upper and lower line
    if not rows or rows[-1] - rows[0] < pic.h * .3: return None
    top, bottom = rows[0], rows[-1]
    left, right = min(white[(top + bottom) // 2]), max(white[(top + bottom) // 2])
    text = [y for y in range(top + 12, bottom - 11) if any(left + 20 < x < right - 20 for x in white[y])]
    return ((text[0] + text[-1]) / 2 - (top + bottom) / 2) / (bottom - top) if text else None


def dump():
    """the picture without the text layer, as palette numbers"""
    time.sleep(2.2)
    data = open(glob.glob(os.path.join(GAME, 'SWGBModern_frame.bmp'))[0], 'rb').read()
    return lambda x, y: data[1078 + (1079 - y) * 1920 + x]


with Session(dlls=sys.argv[1] if len(sys.argv) > 1 else None, Display__Filter='nearest', Enhancements__HDText=1, Enhancements__SmoothFog=1,
             Zoom__Enabled=1, Zoom__MaxOut=100, Zoom__MaxIn=150, Debug__DumpFrameSeconds=1) as s:
    s.campaign(objectives=True)
    move(*s.game(1050, 600)); time.sleep(.5)
    x0, y0 = s.game(690, 708); x1, y1 = s.game(840, 784)
    box = (int(x0), int(y0), int(x1 - x0), int(y1 - y0))
    still = offset(grab(*box))
    film = []
    for n in (1, -1) * 5:
        wheel(n)
        end = time.time() + .3
        while time.time() < end: film.append(grab(*box))
    moved = [abs(o - still) for o in map(offset, film) if o is not None]
    check(len(moved) > 20 and max(moved) < .08, 'label in its button while zooming: at most %.0f%% of its height off, %d pictures' % (max(moved) * 100, len(moved)))
    time.sleep(.5)
    before = dump()
    for path in ([(1141, 700 + k) for k in range(0, 40, 3)] + [(1141, 722)] * 10, [(1141 - k, 740 - k) for k in range(0, 90, 8)]):
        for x, y in path: move(*s.game(x, y)); time.sleep(.03)               # onto the button, a rest, and away
    move(*s.game(1050, 600)); time.sleep(.3)
    after = dump()
    left = sum(before(x, y) != after(x, y) for y in range(728, 758) for x in range(1100, 1200))
    check(left == 0, 'OK button after the cursor crossed it: %d pixels of the game\'s own letters left' % left)
    grab().save('dialog.png')
    check(s.alive(), 'no crash')
sys.exit(1 if failed else 0)
