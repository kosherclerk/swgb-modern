"""Zoom test in the real game: the score (F4) must stay complete, in the same
place and size at every zoom level, and be there only once.
usage: zoom.py [text: 0 original, 1 HD, 2 alternative]"""
import sys
import time

from gamelib import SH, SW, Session, grab, key, move, wheel

hd = int(sys.argv[1]) if len(sys.argv) > 1 else 0


def boxes(pic):
    """bounding boxes and sizes of the score lines that have a pure colour"""
    out = {}
    for y in range(pic.h):
        row = pic.data[y * pic.w * 4:(y + 1) * pic.w * 4]
        for x in range(pic.w):
            b, g, r = row[x * 4], row[x * 4 + 1], row[x * 4 + 2]
            c = 'cyan' if r < 40 and g > 225 and b > 225 else 'green' if r < 40 and g > 225 and b < 40 else 'red' if r > 225 and 70 < g < 130 and 70 < b < 130 else None
            if c:
                q = out.setdefault(c, [x, y, x, y, 0])
                q[0], q[1], q[2], q[3], q[4] = min(q[0], x), min(q[1], y), max(q[2], x), max(q[3], y), q[4] + 1
    return out


failed = 0
with Session(Zoom__Enabled=1, Zoom__MaxOut=70, Zoom__MaxIn=125, Enhancements__HDText=int(hd == 1), Enhancements__AltText=int(hd == 2)) as s:
    s.campaign()
    move(SW - 1, SH // 2 - 100); time.sleep(.9)          # unexplored black under the score
    move(SW // 2, SH // 2 - 200); time.sleep(.3)
    key(0x73); time.sleep(.6)
    k = SW / 1920
    region = (int(SW - 330 * k), int((1080 - 250 - 110) * k), int(330 * k), int(108 * k))
    first = None
    for name, notches in (('100%', []), ('70%', [-1] * 4), ('125%', [1] * 9)):
        for n in notches: wheel(n); time.sleep(.27)
        time.sleep(.6)
        got = boxes(grab(*region))
        if first is None: first = got
        same = set(got) == {'cyan', 'green', 'red'} and all(max(abs(a - b) for a, b in zip(got[c][:4], first[c][:4])) <= 2 and abs(got[c][4] - first[c][4]) < first[c][4] * .25 for c in got)
        failed += not same
        print('%-5s zoom %-5s score lines %s' % ('ok' if same else 'FAIL', name, {c: v for c, v in got.items()}))
        if not same: grab().save('zoom_fail_%s.png' % name.strip('%'))
    if not s.alive(): failed += 1; print('FAIL the game crashed')
sys.exit(1 if failed else 0)
