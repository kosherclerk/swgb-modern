"""The tooltip in the lower left corner while zoomed: its text must stand in its
darkened box, in the same place as without zoom, and both go away together.
usage: tooltip.py [program] [HD text 0|1] [folder with another build's DLLs]"""
import sys
import time

from gamelib import Session, grab, move, wheel

exe = sys.argv[1] if len(sys.argv) > 1 else 'battlegrounds_x1.exe'
hd = int(sys.argv[2]) if len(sys.argv) > 2 else 1
dlls = sys.argv[3] if len(sys.argv) > 3 else None
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print('%-4s %s' % ('ok' if ok else 'FAIL', what))


def look(s):
    """game pixels of the corner: brightness, 0 = black"""
    pic = grab()
    def at(x, y):
        px, py = s.game(x + .5, y + .5)
        return sum(pic.at(int(px), int(py)))
    return [[at(x, y) for x in range(600)] for y in range(690, 829)]


def box(p):
    """the checkerboard: left, top, right, bottom and which of its pixels are black"""
    dark = lambda x, y: p[y][x] == 0 and p[y][x + 1] > 0 and p[y + 1][x + 1] == 0 and p[y + 1][x] > 0
    hits = [(x, y) for y in range(len(p) - 1) for x in range(599) if dark(x, y)]
    if len(hits) < 5000: return None
    odd = sum((x + y) & 1 for x, y in hits) * 2 > len(hits)
    # a row or column belongs to the box when most of its pixels are part of the pattern
    rows = [y for y in range(len(p)) if sum(p[y][x] == 0 for x in range((y + odd) & 1, 540, 2)) > 200]
    cols = [x for x in range(600) if sum(p[y][x] == 0 for y in range((x + odd) & 1, len(p), 2)) > 45]
    return cols[0], rows[0] + 690, cols[-1], rows[-1] + 690, odd


def letters(p):
    """white pixels in the box: the text, and a few of the picture under it"""
    return {(x, y) for y in range(len(p)) for x in range(540) if p[y][x] > 720}


def tip(s):
    move(*s.game(1650, 975)); time.sleep(1.3)      # the mini-map
    p = look(s)
    return box(p), letters(p)


with Session(exe=exe, dlls=dlls, Enhancements__HDText=hd) as s:
    s.campaign()
    first = tip(s)
    move(*s.game(960, 400)); time.sleep(.5)
    text = first[1] - letters(look(s))
    check(first[0] is not None and len(text) > 300, 'without zoom: box %s, %d pixels of text' % (first[0], len(text)))
with Session(exe=exe, dlls=dlls, Enhancements__HDText=hd, Enhancements__SmoothFog=1, Zoom__Enabled=1, Zoom__MaxOut=70, Zoom__MaxIn=150) as s:
    s.campaign()
    for name, steps in (('100%', 0), ('150%', 6), ('70%', -10)):
        for _ in range(abs(steps)): wheel(1 if steps > 0 else -1); time.sleep(.28)
        now = tip(s)
        same = now[0] == first[0]
        check(same, 'zoom %s: box %s' % (name, now[0]))
        there = len(text & now[1]) / len(text)
        check(there > .95, 'zoom %s: %.0f%% of the text in the same place' % (name, there * 100))
        if not same: grab().save('tooltip_fail_%s.png' % name.strip('%'))
        move(*s.game(960, 400)); time.sleep(.5)
        check(box(look(s)) is None, 'zoom %s: gone with its text' % name)
    check(s.alive(), 'no crash')
sys.exit(1 if failed else 0)
