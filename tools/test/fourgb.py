"""The 4 GB option: the copy the launcher makes plays a mission with everything on. At the menu
all free memory below 2 GB is taken away, so that whatever the game, the mod and the graphics
driver need from then on lies above it, where only this copy can have memory.
usage: fourgb.py [program] [renderer]"""
import os
import sys
os.environ.setdefault('SWGB_BESIDE', '1')
from gamelib import *

HALF, FREE, RESERVED, COMMITTED = 0x80000000, 0x10000, 0x2000, 0x1000


class Region(C.Structure):
    _fields_ = [('base', C.c_ulonglong), ('made', C.c_ulonglong), ('p0', C.c_ulong), ('_', C.c_ulong), ('size', C.c_ulonglong),
                ('state', C.c_ulong), ('protect', C.c_ulong), ('kind', C.c_ulong), ('_2', C.c_ulong)]


def regions(h):
    at, r = 0, Region()
    while at < 0xFFFF0000 and kernel.VirtualQueryEx(C.c_void_p(h), C.c_void_p(at), C.byref(r), C.sizeof(r)):
        yield r.base, r.size, r.state
        at = r.base + r.size


def above(h):
    """MB in use above 2 GB"""
    return sum(s for b, s, state in regions(h) if b >= HALF and state == COMMITTED) >> 20


def take_low(h):
    """reserves the free memory below 2 GB; returns the MB taken"""
    kernel.VirtualAllocEx.restype = C.c_void_p
    taken = 0
    for b, s, state in list(regions(h)):
        start, end = (b + 0xFFFF) & ~0xFFFF, min(b + s, HALF - 0x10000)
        if state == FREE and b >= 0x10000 and end - start >= 0x10000 and kernel.VirtualAllocEx(C.c_void_p(h), C.c_void_p(start), C.c_size_t(end - start), RESERVED, 1): taken += end - start
    return taken >> 20


bad = []


def check(what, ok):
    print(('ok    ' if ok else 'WRONG ') + what, flush=True)
    if not ok: bad.append(what)


exe = program()
copy = launched(exe, '4gb')
try:
    check('a 4 GB copy is started: ' + copy, copy == exe[:-4] + '.4gb.exe')
    with Session(exe=copy, Enhancements__HDText=1, Enhancements__SmoothFog=1, Zoom__Enabled=1, Display__Renderer=sys.argv[1] if len(sys.argv) > 1 else 'auto') as s:
        h, before = s.p._handle, above(s.p._handle)
        print('memory taken below 2 GB: %d MB' % take_low(h))
        s.campaign()
        check('a mission runs', s.alive() and s.screen('Game Screen'))
        for n in range(4): wheel(-1); time.sleep(.3)
        time.sleep(.5); far = grab()
        for n in range(8): wheel(1); time.sleep(.2)
        for k in (0x27, 0x28, 0x25, 0x26): key(k, True); time.sleep(.5); key(k, False)
        near = grab(); near.save('fourgb_%s.png' % exe[:-4])
        check('zoom and scrolling draw', len(set(memoryview(near.data).cast('I')[::997])) > 200 and far.data != near.data)
        used = above(h); print('in use above 2 GB: %d MB, before %d MB' % (used, before))
        check('memory above 2 GB is used', used > before + 20)       # 46 to 90 MB, less on a busy PC
        key(0x72); time.sleep(.3); key(0x72)
        check('still running', s.alive())
finally:
    if copy != exe and os.path.exists(os.path.join(GAME, copy)): os.remove(os.path.join(GAME, copy))
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
