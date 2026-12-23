"""Zoom and the windows over the battlefield, with HD text. While a menu or window
is open the wheel does nothing and the view is at 100%; closing it brings the
zoom back. A button's label stays in its button on the way there, and moving the
cursor over the OK button must not take its letters apart.
usage: dialog.py [program] [folder with another build's DLLs]"""
import glob
import os
import sys
import time

from gamelib import GAME, Session, click, grab, key, move, wheel, program

exe = program()

failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print('%-4s %s' % ('ok' if ok else 'FAIL', what))


def offset(pic):
    """how far the label is from the middle of the Objectives button, in button heights"""
    white = [[x for x in range(pic.w) if min(pic.data[(y * pic.w + x) * 4:(y * pic.w + x) * 4 + 3]) > 235] for y in range(pic.h)]
    frame = white if 'x2' not in exe else [                                 # blue in Expanding Fronts
        [x for x in range(pic.w) if pic.data[(y * pic.w + x) * 4] > 130 and pic.data[(y * pic.w + x) * 4 + 2] < 90] for y in range(pic.h)]
    rows = [y for y, r in enumerate(frame) if len(r) > pic.w * .5]          # the frame's upper and lower line
    if not rows or rows[-1] - rows[0] < pic.h * .3: return None
    top, bottom = rows[0], rows[-1]
    left, right = min(frame[(top + bottom) // 2]), max(frame[(top + bottom) // 2])
    text = [y for y in range(top + 12, bottom - 11) if any(left + 20 < x < right - 20 for x in white[y])]
    return ((text[0] + text[-1]) / 2 - (top + bottom) / 2) / (bottom - top) if text else None


def dump():
    """the picture without the text layer, as palette numbers"""
    time.sleep(2.2)
    for _ in range(50):                                 # written anew every second: not half of it
        data = open(glob.glob(os.path.join(GAME, 'SWGBModern_frame.bmp'))[0], 'rb').read()
        if len(data) >= 1078 + 1920 * 1080: break
        time.sleep(.02)
    return lambda x, y: data[1078 + (1079 - y) * 1920 + x]


def view():
    """a part of the battlefield that no window covers"""
    x0, y0 = s.game(330, 330); x1, y1 = s.game(600, 780)
    return grab(int(x0), int(y0), int(x1 - x0), int(y1 - y0))


def same(a, b):
    """units and water move, the ground doesn't"""
    n = a.w * a.h
    return sum(a.data[i * 4:i * 4 + 3] == b.data[i * 4:i * 4 + 3] for i in range(0, n, 7)) / (n / 7) > .75


def zoom_to(steps):
    for _ in range(abs(steps)): wheel(1 if steps > 0 else -1); time.sleep(.3)
    move(*s.game(1050, 600)); time.sleep(.6)


def objectives(): click(*s.game(1868, 937))


with Session(exe=exe, dlls=sys.argv[1] if len(sys.argv) > 1 else None, Display__Filter='nearest', Enhancements__HDText=1, Enhancements__SmoothFog=1,
             Zoom__Enabled=1, Zoom__MaxOut=70, Zoom__MaxIn=150, Debug__DumpFrameSeconds=1) as s:
    s.campaign()
    zoom_to(0); full = view()
    for name, steps in (('in', 3), ('out', -3)):
        zoom_to(steps); zoomed = view()
        check(not same(zoomed, full), 'zoomed %s: the wheel works on the battlefield' % name)
        for what, open_ in (('game menu', lambda: key(0x79)), ('objectives', objectives)):
            open_(); time.sleep(1); opened = view()
            check(same(opened, full), '%s opened while zoomed %s: 100%%' % (what, name))
            zoom_to(2); check(same(view(), opened), '%s: the wheel does nothing' % what)
            key(0x1B); time.sleep(1)
            check(same(view(), zoomed), '%s closed: zoomed %s again' % (what, name))
        key(0x0D); time.sleep(.5); zoom_to(1)
        check(same(view(), zoomed), 'chat line: zoomed %s as before, the wheel does nothing' % name)
        key(0x1B); time.sleep(.5)
        zoom_to(-steps)

    zoom_to(1)
    x0, y0 = s.game(690, 708); x1, y1 = s.game(840, 784)
    box = (int(x0), int(y0), int(x1 - x0), int(y1 - y0))
    film = []
    for n in range(5):
        objectives()
        end = time.time() + .6
        while time.time() < end: film.append(grab(*box))
        still = offset(film[-1])
        if n < 4: key(0x1B); time.sleep(.6)
    different = {p.data: p for p in film}.values()
    moved = [abs(o - still) for o in map(offset, different) if o is not None]
    check(len(moved) > 5 and max(moved, default=1) < .08, 'label in its button while the view goes to 100%%: at most %.0f%% of its height off, %d pictures' % (max(moved, default=1) * 100, len(moved)))
    move(*s.game(1050, 600)); time.sleep(.5)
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
