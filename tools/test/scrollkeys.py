"""Scroll shortcuts with Ctrl, Alt or Shift. The original game ends as soon as the map shows: it
uses the key with the bits of Ctrl, Alt and Shift as a place in a list of 256 keys.
Right is Ctrl+Right here, left Shift+Alt+J, and up and down stay as they are.
usage: scrollkeys.py [program] [folder with the dlls] [picture: only the picture is changed]"""
import struct
import sys
import zlib
from gamelib import *

exe = program(); ef = 'x2' in exe; bad = 0
dlls = next((a for a in sys.argv[1:] if os.path.isdir(a)), None)
CTRL, SHIFT, ALT, LEFT, UP, RIGHT, DOWN, J = 0x11, 0x10, 0x12, 0x25, 0x26, 0x27, 0x28, ord('J')


def check(what, ok):
    global bad
    print(('ok    ' if ok else 'WRONG ') + what, flush=True); bad += not ok


def defaults():
    """the game's own hotkeys, which the launcher has too"""
    source = open(os.path.join(ROOT, 'src', 'launcher', 'Core', 'Hotkeys.cs'), encoding='utf-8-sig').read()
    name = 'ExpandingFronts' if ef else 'CloneCampaigns' if '_x1' in exe.lower() else 'BaseGame'
    import base64
    return zlib.decompress(base64.b64decode(''.join(re.findall('"([^"]+)"', source.split('const string %s =' % name)[1].split(';')[0]))), -15)


def changed(file, group, changes):
    """changes: command -> (key, ctrl, alt, shift)"""
    d = bytearray(file); at = 8
    for _ in range(group): at += 4 + 12 * struct.unpack_from('<i', d, at)[0]
    for command, (key, *mods) in changes.items():
        e = at + 4 + 12 * command; struct.pack_into('<i', d, e, key); d[e + 8:e + 11] = bytes(mods)
    z = zlib.compressobj(9, zlib.DEFLATED, -15)
    return z.compress(bytes(d)) + z.flush()


def view(): return tuple(float(v) for v in open(os.path.join(GAME, 'camera.csv')).read().split('\n')[-2].split(',')[1:3])


def moved(*keys):
    """how far the map goes while these are held"""
    time.sleep(.3); a = view()
    for k in keys: key(k, True)
    time.sleep(.5)
    for k in reversed(keys): key(k, False)
    time.sleep(.2); b = view()
    return b[0] - a[0], b[1] - a[1]


if __name__ == '__main__':
    files = [os.path.join(GAME, 'player%d%s' % (n, '.hk2' if ef else '.hki')) for n in range(1, 5)]
    kept = {f: open(f, 'rb').read() for f in files if os.path.exists(f)}
    try:
        for f in files: open(f, 'wb').write(changed(defaults(), 2, {0: (J, 0, 1, 1), 1: (RIGHT, 1, 0, 0)}))
        with Session(exe=exe, dlls=dlls, Debug__CameraTrace=1, Zoom__Enabled=0, General__Use='picture' if 'picture' in sys.argv else 'everything') as s:
            s.campaign(); time.sleep(.5)
            check('the battle starts', s.alive())
            if s.alive():
                move(SW // 2, SH // 2 - 200); time.sleep(.3)
                still, plain, right, left, half, down = moved(), moved(RIGHT), moved(CTRL, RIGHT), moved(SHIFT, ALT, J), moved(SHIFT, J), moved(DOWN)
                check('no key: it stands still %s' % (still,), still == (0, 0))
                check('Right without Ctrl does nothing %s' % (plain,), plain == (0, 0))
                check('Ctrl+Right scrolls %s' % (right,), right != (0, 0))
                check('Shift+Alt+J goes the other way %s' % (left,), left != (0, 0) and left[0] * right[0] < 0)
                check('Shift+J does nothing %s' % (half,), half == (0, 0))
                check('Down scrolls as before %s' % (down,), down != (0, 0))
                check('the game runs', s.alive())
    finally:
        for f in files:
            if f in kept: open(f, 'wb').write(kept[f])
            elif os.path.exists(f): os.remove(f)
    sys.exit(1 if bad else 0)
