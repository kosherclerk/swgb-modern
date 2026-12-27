"""Filter=auto: the same picture as Nearest where the game is enlarged by a whole number, as Sharp elsewhere.
Compared in a paused battle (nothing moves) and in the main menu.
usage: autofilter.py [battlegrounds_x1.exe | battlegrounds_x2.exe]"""
import os
import sys
import time

from gamelib import GAME, SH, SW, Session, grab, ini_with, key, move, program

exe = program()
ini = os.path.join(GAME, 'SWGBModern.ini')
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print('%-4s %s' % ('ok' if ok else 'FAIL', what), flush=True)


def shown(f):
    """the picture with this filter, switched while the game runs"""
    open(ini + '.new', 'w').write(ini_with(open(ini).read(), {'Display.Filter': f}))
    for _ in range(20):                          # in one step: the game may be reading it
        try: os.replace(ini + '.new', ini); break
        except PermissionError: time.sleep(.05)
    time.sleep(1.6)
    return grab()


def compare(where, whole):
    auto, nearest, sharp, again = (shown(f) for f in ('auto', 'nearest', 'sharp', 'auto'))
    check(auto.data == again.data, where + ': nothing moves in the picture')
    check((auto.data == nearest.data) == whole, '%s: %s Nearest' % (where, 'the same as' if whole else 'not'))
    if not whole: check(auto.data == sharp.data, where + ': the same as Sharp')
    auto.save('autofilter %s.png' % where)


for scale in (2, 1.5):
    w, h = int(SW / scale), int(SH / scale)
    with Session(exe=exe, ef={'Resolution Patch Enabled': 0} if 'x2' in exe else None, Display__GameWidth=w, Display__GameHeight=h) as s:
        move(SW // 2, 20)
        if scale == 2: compare('main menu', SW % 800 == 0 and SH % 600 == 0)
        if h < 600:                                                    # the game would take 800x600 instead
            print('left out: a battle at exactly twice the size, which this screen is too small for (%dx%d)' % (w, h), flush=True)
            continue
        s.campaign(); key(0x79); time.sleep(1.5)                       # F10: the game menu
        compare('battle at %dx%d' % (w, h), scale == 2)
        check(s.alive(), 'the game runs')
print('ok' if not failed else '%d wrong' % failed)
sys.exit(failed != 0)
