"""Camera movement test in the real game: every displayed frame of a scroll must
move the picture by the same number of pixels, and only in the scroll direction.
Uses the exact view positions the DLL records ([Debug] CameraTrace), so it needs
no guessing from screenshots. Also changes of direction with both keys down, and
pictures that come late because the world takes long to calculate.
usage: camera.py [program] [smoothfog 0|1] [renderer] [hz] [own]
hz: as on a monitor that fast (VSync off, limited to that many pictures)
own: Expanding Fronts sets the size of the game itself"""
import ctypes as C
import os
import struct
import sys
import time
from collections import Counter

from gamelib import GAME, SH, SW, Session, key, move, program

exe = program(); own = 'own' in sys.argv
if own: sys.argv.remove('own')
fog = int(sys.argv[1]) if len(sys.argv) > 1 else 0
renderer = sys.argv[2] if len(sys.argv) > 2 else 'auto'
hz = int(sys.argv[3]) if len(sys.argv) > 3 else 0
fast = dict(Display__VSync=0, Display__MaxFPS=hz, Fixes__GameFPS=int(os.environ.get("FPS", 165))) if hz else {}
RUNS = [('mouse right', (SW - 1, SH // 2 - 100)), ('mouse left', (0, SH // 2 - 100)), ('mouse down', (SW // 2, SH - 1)), ('mouse up', (SW // 2, 0)),
        ('mouse up-right', (SW - 1, 0)), ('mouse down-left', (0, SH - 1)),
        ('keys right', (0x27,)), ('keys left', (0x25,)), ('keys down', (0x28,)), ('keys up', (0x26,)), ('keys down-right', (0x28, 0x27, 1)), ('keys up-left', (0x26, 0x25, 1))]


def rows(name='camera.csv'):
    """time and place of every picture: that the game made, or (shown.csv) that the presenter took for the screen"""
    out = []
    for line in open(os.path.join(GAME, name)).read().splitlines():
        a = line.split(',')
        if len(a) == 3:
            out.append((float(a[0]), int(a[1]), int(a[2])))
    return out


def slow_world(pid, ms):
    """Every eighth calculation of the world takes so much longer, as in a large battle: the call of
    the game screen's update (0x5EFAD7 in Clone Campaigns) goes through a loop that reads the clock."""
    k = C.windll.kernel32
    k.OpenProcess.restype = k.VirtualAllocEx.restype = C.c_void_p
    h = C.c_void_p(k.OpenProcess(0x38, 0, pid))
    at, now = 0x5EFAD7, C.create_string_buffer(5)
    k.ReadProcessMemory(h, C.c_void_p(at), now, 5, None)
    if now.raw != b'\xe8' + struct.pack('<i', 0x4F8290 - at - 5): return False
    page = k.VirtualAllocEx(h, None, 0x1000, 0x3000, 0x40)
    clock = b'\xff\x15' + struct.pack('<I', 0x6543EC)            # call [timeGetTime]
    wait = b'\x53' + clock + b'\x8b\xd8' + clock + b'\x2b\xc3\x83\xf8' + bytes([ms]) + b'\x72\xf3\x5b'   # push ebx; mov ebx,eax; again: sub eax,ebx; cmp eax,ms; jb again; pop ebx
    count = struct.pack('<I', page + 0x800)
    code = b'\x51\xff\x05' + count + b'\xf6\x05' + count + b'\x07\x75' + bytes([len(wait)]) + wait + b'\x59\xe9'    # push ecx; inc [count]; test byte [count],7; jne on; ...; on: pop ecx; jmp
    code += struct.pack('<i', 0x4F8290 - page - len(code) - 4)
    call = b'\xe8' + struct.pack('<i', page - at - 5)
    return bool(k.WriteProcessMemory(h, C.c_void_p(page), code, len(code), None) and k.WriteProcessMemory(h, C.c_void_p(at), call, 5, None))


failed = 0
with Session(exe=exe, ef={'Resolution Patch Enabled': 1} if own else None, dlls=os.environ.get('DLLS'), Enhancements__SmoothFog=fog, Display__Renderer=renderer, Debug__CameraTrace=1, **fast) as s:
    s.campaign()
    mid = (SW // 2, SH // 2 - 200)
    move(*mid); time.sleep(.5)
    for name, how in RUNS:
        start = len(rows())
        if name.startswith('mouse'):
            move(*how); time.sleep(.75); move(*mid)
        else:
            keys = how[:2] if len(how) == 3 else how
            for k in keys: key(k, True)
            time.sleep(.75)
            for k in keys: key(k, False)
        time.sleep(.25)
        r = rows()[max(0, start - 1):]
        steps = [(b[1] - a[1], b[2] - a[2]) for a, b in zip(r, r[1:])]
        gaps = [b[0] - a[0] for a, b in zip(r, r[1:])]
        moving = [i for i, d in enumerate(steps) if d != (0, 0)]
        cut = slice(moving[0], moving[-1] + 1) if moving else slice(0, 0)
        steps, gaps = steps[cut], gaps[cut]
        body, gaps = steps[5:-5], gaps[5:-5]                         # two keys go down (and up) a few frames apart
        common = Counter(body).most_common(1)[0] if body else ((0, 0), 0)
        usual = sorted(gaps)[len(gaps) // 2] if gaps else 0
        # A frame that came n frame times after the last one must move n steps
        # (the speed stays the same): late, but not uneven. Anything else is jitter.
        late, odd = [], []
        for d, g in zip(body, gaps):
            if d == common[0]: continue
            n = next((n for n in range(2, 9) if d == (common[0][0] * n, common[0][1] * n)), 0)
            (late if n and g > usual * (n - .5) else odd).append((d, round(g)))
        ok = len(body) >= 20 and common[0] != (0, 0) and len(odd) <= len(body) // (20 if hz else 25) and len(late) <= len(body) // 10
        if hz and body and abs(sum(gaps) / len(gaps) - 1000 / hz) > 1000 / hz * .1: ok = False   # fewer pictures than wanted
        failed += not ok
        print('%-5s %-16s %2d frames, %.1f ms, step %s, different: %d %s late: %d %s' % ('ok' if ok else 'FAIL', name, len(body), sum(gaps) / max(1, len(gaps)), common[0], len(odd), dict(Counter(odd).most_common(4)) if odd else '', len(late), dict(Counter(late).most_common(4)) if late else ''))
    # A new direction, pressed while the opposite key is still down: the map has to turn at
    # once, and turn back when the new key goes up first. The engine alone let left and up win.
    for name, old, new, way in (('left to right', 0x25, 0x27, (1, 0)), ('right to left', 0x27, 0x25, (-1, 0)), ('up to down', 0x26, 0x28, (0, 1)), ('down to up', 0x28, 0x26, (0, -1))):
        def went():
            """the directions of the pictures since the last call, without repeats"""
            global seen
            r = rows(); new_ones = r[seen - 1:]; seen = len(r)
            ways = [tuple((d > 0) - (d < 0) for d in (b[1] - a[1], b[2] - a[2])) for a, b in zip(new_ones, new_ones[1:])]
            ways = [w for w in ways if w != (0, 0)]                 # a late picture: the map stood still in it
            return [w for i, w in enumerate(ways) if not i or ways[i - 1] != w]
        back = (-way[0], -way[1])
        seen = len(rows())
        key(old, True); time.sleep(.3); first = went()
        key(new, True); time.sleep(.3); both = went()
        key(new, False); time.sleep(.3); again = went()
        key(new, True); time.sleep(.1); key(old, False); time.sleep(.3); after = went()
        key(new, False); time.sleep(.3); went()
        # one picture may still go the old way after a key changed
        ok = first == [back] and both in ([way], [back, way]) and again in ([back], [way, back]) and after in ([way], [back, way])
        failed += not ok
        print('%-5s %-16s %s' % ('ok' if ok else 'FAIL', name, '' if ok else 'old key %s, both %s, old key %s, new key %s' % (first, both, again, after)))
    # A late picture has to show the map where it belongs at that time. The engine moves the camera
    # before it calculates the world: the late picture then moved one step, and the next one two.
    # The addresses are those of Clone Campaigns and Expanding Fronts; the base game has the same code.
    period = 1000 / hz if hz else 1000 / 60
    if slow_world(s.p.pid, round(period * 2.4 - 4)):
        good, bad = 0, []
        for k in (0x27, 0x25) * 2:
            start = len(rows('shown.csv'))
            key(k, True); time.sleep(1.2); key(k, False); time.sleep(.3)
            r = rows('shown.csv')[max(0, start - 1):]
            r = r[:1] + [b for a, b in zip(r, r[1:]) if a[1:] != b[1:]]   # the presenter also looks when there is nothing new
            steps = [abs(b[1] - a[1]) for a, b in zip(r, r[1:])]
            gaps = [b[0] - a[0] for a, b in zip(r, r[1:])]
            moving = [i for i, d in enumerate(steps) if d]
            if len(moving) < 20: bad.append('no movement'); continue
            one = Counter(steps[i] for i in moving).most_common(1)[0][0]
            for i in range(moving[0] + 5, moving[-1] - 5):
                if 2.1 < gaps[i] / period < 2.8 and max(gaps[i - 1], gaps[i + 1]) < 1.3 * period:
                    if (steps[i], steps[i + 1]) == (2 * one, one): good += 1
                    else: bad.append((steps[i] / one, steps[i + 1] / one))
        ok = good + len(bad) >= 12 and len(bad) <= (good + len(bad)) // 5
        failed += not ok
        print('%-5s %-16s %d of %d move on in time %s' % ('ok' if ok else 'FAIL', 'late pictures', good, good + len(bad), dict(Counter(bad).most_common(4)) if bad else ''))
    elif exe != 'Battlegrounds.exe':
        failed += 1
        print('FAIL late pictures: the call is not where it was')
    if not s.alive():
        failed += 1
        print('FAIL the game crashed')
print('camera (SmoothFog=%d, %s): %s' % (fog, renderer, 'FAIL' if failed else 'ok'))
sys.exit(1 if failed else 0)
