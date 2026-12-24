"""Zoom with the keyboard: Ctrl+Plus and Ctrl+Minus do what the wheel does,
Ctrl+Backspace goes back to 100%, holding a key repeats it. In a menu and while a chat
line is written they do nothing, and without Ctrl the keys stay the game's.
usage: zoomkeys.py [program] [folder with another build's DLLs]"""
import sys
from gamelib import *

exe = program()
failed = 0
CTRL, PLUS, MINUS, BACK = 0x11, 0xBB, 0xBD, 0x08


def check(ok, what):
    global failed
    failed += not ok
    print('%-4s %s' % ('ok' if ok else 'FAIL', what), flush=True)


def field(): time.sleep(.7); return grab(SW // 10, SH // 20, SW * 8 // 10, SH * 6 // 10)


def same(a, b):
    """units and water move, the ground doesn't"""
    n = a.w * a.h
    return sum(a.data[i * 4:i * 4 + 3] == b.data[i * 4:i * 4 + 3] for i in range(0, n, 7)) / (n / 7) > .8


def ctrl(k, times=1):
    key(CTRL, True)
    for _ in range(times): key(k); time.sleep(.3)
    key(CTRL, False)


own = {'ef': {'Resolution Patch Enabled': 1}} if 'own' in sys.argv else {}           # Expanding Fronts at its own size: only closer
if own: sys.argv.remove('own')
with Session(exe=exe, dlls=sys.argv[1] if len(sys.argv) > 1 else None, **own, Zoom__Enabled=1, Zoom__MaxOut=60, Zoom__MaxIn=150) as s:
    s.campaign(); move(SW // 2, SH // 2); key(0x72); full = field()                 # F3: nothing moves
    ctrl(PLUS, 3); close = field(); check(not same(close, full), 'Ctrl+Plus zooms in')
    ctrl(BACK); check(same(field(), full), 'Ctrl+Backspace: 100%')
    for _ in range(3): wheel(1); time.sleep(.3)
    check(same(field(), close), 'the same steps as the wheel'); ctrl(BACK)
    ctrl(MINUS, 3); far = field(); check(same(far, full) == bool(own), 'Ctrl+Minus zooms out' + (' no further than 100%' if own else ''))
    ctrl(PLUS, 1); ctrl(BACK); check(same(field(), full), 'back at 100% from there')
    key(PLUS); key(MINUS); check(same(field(), full), 'without Ctrl they do nothing here')
    key(0x79); time.sleep(.6); ctrl(PLUS, 3); key(0x1B); check(same(field(), full), 'nothing while the menu is open')
    key(0x72); key(0x0D); time.sleep(.5); text('AB'); ctrl(PLUS, 3); key(0x1B); time.sleep(.3); key(0x72); check(same(field(), full), 'nothing while a chat line is written')
    grab().save('zoomkeys.png'); check(s.alive(), 'the game runs')
sys.exit(1 if failed else 0)
