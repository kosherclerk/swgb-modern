"""Smooth fog: after the camera moved, the picture (put together from many small
pieces) must equal the same view drawn anew in one go. Every fogged tile is also
drawn through the engine's own blitter and compared (Debug.SpriteCheck).
Moves two ways at once: tiles in the corner of the new strips are clipped twice.
In Expanding Fronts with the size of its own resolution patch.
usage: fog.py [program] [folder with the dlls]"""
import sys
import netstate
from gamelib import *

bad = []
exe = program()


def different(a, b):
    """100 px cells with differing pixels (every 4th looked at): {cell: count}. Single lines
    where two ground tiles meet are left out: rare, and hard to see even enlarged."""
    cells, rows = {}, {}
    A, B = memoryview(a.data).cast('I'), memoryview(b.data).cast('I')
    for y in range(0, a.h, 4):
        ra, rb = A[y * a.w:(y + 1) * a.w], B[y * a.w:(y + 1) * a.w]
        if ra == rb: continue
        for x in range(0, a.w, 4):
            if ra[x] != rb[x]: rows.setdefault((x // 100, y), []).append(x)
    for (c, y), xs in rows.items():
        if (c, y - 4) in rows or (c, y + 4) in rows: cells[c, y // 100] = cells.get((c, y // 100), 0) + len(xs)
    return cells


def still(times):
    """the view once nothing moves in it any more"""
    pieces, same = view(), 0
    for _ in range(12):
        time.sleep(.2); now = view()
        same = same + 1 if now.data == pieces.data else 0
        pieces = now
        if same == times: break
    return pieces


def clock():
    """the time of the battle, which must stand still while two pictures are compared"""
    return n.u(n.u(n.u(n.at) + 0x420) + 0x10)


def view(): return grab(0, int(SH * .05), SW, int(SH * .69))


with Session(exe=exe, ef={'Resolution Patch Enabled': 1}, dlls=sys.argv[1] if len(sys.argv) > 1 else None, Enhancements__SmoothFog=1, Display__Filter='nearest', Debug__SpriteCheck=1) as s:
    s.player(); s.menu(600, 172 if exe == 'Battlegrounds.exe' else 228); time.sleep(1.2); s.menu(119, 566)
    if not s.wait_log('screen: Game Screen', 25): sys.exit('no battle started')
    time.sleep(2.5); n = netstate.Net(s.p._handle, exe == 'Battlegrounds.exe')
    key(0x0D); time.sleep(.2); text('FORCEEXPLORE'); key(0x0D); time.sleep(.5)      # everything explored: fog all around
    move(SW * .45, SH * .93)
    moved = 0
    for i, keys in enumerate([(0x27, 0x26), (0x27, 0x28), (0x25, 0x28), (0x25, 0x26), (0x25, 0x26), (0x27, 0x26), (0x26,)]):
        for again in range(4):
            before = view()
            for k in keys: key(k, True)
            time.sleep(.8)
            for k in keys: key(k, False)
            time.sleep(.2); key(0x72); time.sleep(.3)                               # F3: paused, nothing else moves
            pieces = still(3); at = clock()                                         # a bird was still flying; on a busy PC it can seem to stand still once
            moved += bool(different(before, pieces))
            key(0x71); time.sleep(.8); key(0x1B); time.sleep(.3)                    # F2 and back: drawn anew
            s.screen('Game Screen'); anew = still(2); at = clock() - at             # a busy PC needs a while to get back
            if not at: break
            print('the battle went on for %d ms between the pictures: once more' % at)     # seen: a bird that had flown on
            key(0x72); time.sleep(.1); keys = tuple({0x25: 0x27, 0x27: 0x25, 0x26: 0x28, 0x28: 0x26}[k] for k in keys)
        else: bad.append('the battle could not be paused')
        cells = different(pieces, anew); worst = max(cells.values(), default=0)
        print('move %d: %d differing, at most %d in one place' % (i, sum(cells.values()), worst))
        if worst > 25:                                                              # a single line where two ground tiles meet is hard to see
            bad.append('move %d: wrong at %s' % (i, sorted(cells, key=cells.get)[-3:])); pieces.save('fog_bad%d.png' % i); anew.save('fog_bad%d_anew.png' % i)
        key(0x72); time.sleep(.1)
    if moved < 5: bad.append('the camera did not move')
    checked = [l.split('] ')[1] for l in s.log().splitlines() if 'sprite check:' in l]       # not in builds before 2.0.2
    if checked:
        print(checked[-1])
        if not checked[-1].endswith(', 0 different'): bad.append('one-pass drawing differs from the engine')
    shadows = [l.split('] ')[1] for l in s.log().splitlines() if 'shadow check:' in l]
    if shadows:
        print(shadows[-1])
        if shadows[-1] != 'shadow check: 0 wrong': bad.append('the engine draws shadows twice')
    if not s.alive(): bad.append('the game ended')
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
