"""The game draws only the visible part of the battlefield once the zoom rests.
The same steps in two games, one with [Debug] DrawAll=1: every picture of the
battlefield must be the same in both. usage: zoomview.py [program] [HD text 0|1]"""
import sys
from gamelib import *

exe = program()
hd = int(sys.argv[1]) if len(sys.argv) > 1 else 0
K = SH / 1080


def at(x, y): return int(x * K), int(y * K)


def messages_over(s):
    """The mission's messages change by the clock, also in a paused game: 5 and 12 s after the start of
    the battle, with any kind of drawing. On a slow PC the pause comes between them, and the two games
    could show different ones. So wait until the last one is gone (each stays for 7 s)."""
    start = next(int(re.match(r'\[\s*(\d+)\]', l).group(1)) for l in s.log().splitlines() if 'screen: Game Screen' in l)
    def age(): return (C.windll.kernel32.GetTickCount() - start) / 1000
    paused, changes = age(), []
    if paused > 3 or WINE:                                     # Wine starts battles slower
        last, since, end = None, age(), time.time() + 40
        while age() - since < 8.5 and time.time() < end:
            p = grab(0, 0, SW // 2, int(300 * K)).data
            if last is not None and p != last: changes.append('%.1f' % age()); since = age()
            last = p; time.sleep(.05)
    print('paused %.1f s after the start; messages changed at %s' % (paused, ', '.join(changes) or '-'))


def steps(s):
    s.campaign()
    key(0x72); move(*at(960, 60)); time.sleep(.5)               # F3: nothing moves by itself
    messages_over(s); time.sleep(1.5); yield 'still'
    key(0x73); time.sleep(.6); yield 'score'                    # F4
    key(0x73); time.sleep(.6); yield 'score off'
    move(*at(1650, 975)); time.sleep(1.3); yield 'tooltip'
    move(*at(960, 60)); time.sleep(.6); yield 'tooltip gone'
    for n in range(3): wheel(-1); time.sleep(.3)
    time.sleep(.5); yield 'zoomed out'
    time.sleep(1.8); yield 'zoomed out, at rest'
    click(*at(1545, 955)); move(*at(960, 60)); time.sleep(.6); yield 'other place'
    key(0x73); time.sleep(.6); yield 'score, zoomed out'
    for n in range(6): wheel(1); time.sleep(.3)
    time.sleep(2.2); yield 'closer'
    for n in range(8): wheel(-1); time.sleep(.3)
    time.sleep(.8); yield 'furthest'
    key(0x73); time.sleep(2); yield 'furthest, at rest'


def differing(a, b):
    p, q = memoryview(a.data).cast('I'), memoryview(b.data).cast('I')
    return sum(1 for x, y in zip(p, q) if (x ^ y) & 0xFFFFFF)


def no_label(p):
    """without the "Zoom 75%" at the top right: it fades by the clock, not at the same moment in both games"""
    d = bytearray(p.data)
    for y in range(int(45 * K)): d[(y * SW + SW - int(200 * K)) * 4:(y + 1) * SW * 4] = bytes(int(200 * K) * 4)
    p.data = bytes(d); return p


def few(n, a): return n < len(a.data) / 4 / 2000


def run(like=None, **more):
    """the pictures; None if the first is not the one in `like`: paused at another moment"""
    with Session(exe=exe, Zoom__Enabled=1, Enhancements__HDText=hd, **more) as s:
        out = []
        for name in steps(s):
            p = grab(0, 0, SW, int(828 * K)); out.append((name, no_label(p) if name == 'zoomed out' else p))
            if like and len(out) == 1 and not few(differing(like, out[0][1]), like): return None
        if 'map view: ok' not in s.log(): sys.exit('FAIL  the map view was not found')
        if not s.alive(): sys.exit('FAIL  the game closed')
        return out


def pair():
    """two games paused at the same moment. On a busy PC the first can be the odd one, so it is taken anew too"""
    for _ in range(3):
        part = run()
        for _ in range(3):
            whole = run(part[0][1], Debug__DrawAll=1)
            if whole: return part, whole
    sys.exit('FAIL  the still picture differs in 9 of 9 games')


# A step that differs is looked at in up to two more pairs; a fault of the drawing is there in all.
bad = None
for turn in range(3):
    part, whole = pair()
    now = set()
    for (name, a), (_, b) in zip(part, whole):
        if bad is not None and name not in bad: continue
        n = differing(a, b)
        if not few(n, a): now.add(name)
        print('%-4s %-20s %d of %d pixels differ' % ('ok' if few(n, a) else 'FAIL', name, n, len(a.data) // 4))
        if n: a.save('zoomview_%s_1.png' % name); b.save('zoomview_%s_2.png' % name)
    bad = now
    if not bad: break
sys.exit(1 if bad else 0)
