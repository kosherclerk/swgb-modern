"""Smooth fog: after the camera moved, the picture (put together from many small
pieces) must equal the same view drawn anew in one go.
Moves two ways at once: tiles in the corner of the new strips are clipped twice.
In Expanding Fronts with the size of its own resolution patch.
usage: fog.py [program] [folder with the dlls]"""
import sys
from gamelib import *

bad = []
exe = program()


def different(a, b):
    """100 px cells with differing pixels (every 4th looked at): {cell: count}"""
    cells = {}
    A, B = memoryview(a.data).cast('I'), memoryview(b.data).cast('I')
    for y in range(0, a.h, 4):
        ra, rb = A[y * a.w:(y + 1) * a.w], B[y * a.w:(y + 1) * a.w]
        if ra == rb: continue
        for x in range(0, a.w, 4):
            if ra[x] != rb[x]: cells[x // 100, y // 100] = cells.get((x // 100, y // 100), 0) + 1
    return cells


def view(): return grab(0, int(SH * .05), SW, int(SH * .69))


with Session(exe=exe, ef={'Resolution Patch Enabled': 1}, dlls=sys.argv[1] if len(sys.argv) > 1 else None, Enhancements__SmoothFog=1, Display__Filter='nearest') as s:
    s.player(); s.menu(600, 228); time.sleep(1.2); s.menu(119, 566)
    s.wait_log('screen: Game Screen', 25); time.sleep(2.5)
    key(0x0D); time.sleep(.2); text('FORCEEXPLORE'); key(0x0D); time.sleep(.5)      # everything explored: fog all around
    move(SW * .45, SH * .93)
    moved = 0
    for i, keys in enumerate([(0x27, 0x26), (0x27, 0x28), (0x25, 0x28), (0x25, 0x26), (0x25, 0x26), (0x27, 0x26), (0x26,)]):
        before = view()
        for k in keys: key(k, True)
        time.sleep(.8)
        for k in keys: key(k, False)
        time.sleep(.2); key(0x72); time.sleep(.3)                                   # F3: paused, nothing else moves
        pieces = view(); moved += bool(different(before, pieces))
        key(0x71); time.sleep(.8); key(0x1B); time.sleep(.6)                        # F2 and back: drawn anew
        cells = different(pieces, view()); worst = max(cells.values(), default=0)
        print('move %d: %d differing, at most %d in one place' % (i, sum(cells.values()), worst))
        if worst > 25:                                                              # a single line where two ground tiles meet is hard to see
            bad.append('move %d: wrong at %s' % (i, sorted(cells, key=cells.get)[-3:])); pieces.save('fog_bad%d.png' % i)
        key(0x72); time.sleep(.1)
    if moved < 5: bad.append('the camera did not move')
    if not s.alive(): bad.append('the game ended')
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
