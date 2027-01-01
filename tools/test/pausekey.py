"""Every press of F3 and of the Pause key must pause the battle or end the pause: right after the
start of a battle, and however quickly one press follows the other. Reads the engine's own flag.
usage: pausekey.py [program]"""
import sys
from gamelib import *
from netstate import Net

exe = program(); bad = 0
with Session(exe=exe) as s:
    s.player(); s.menu(600, 228 if '_x' in exe else 170)
    if not s.screen('MP Setup Screen', 10): sys.exit('no battle settings')
    s.menu(119, 566); s.wait_log('screen: Game Screen', 40)
    net = Net(s.p._handle, '_x' not in exe)

    def press(k, want, what):
        """want: paused afterwards?"""
        global bad
        key(k); end = time.time() + 1
        while net.paused() != want and time.time() < end: time.sleep(.01)
        if net.paused() != want: bad += 1; print('WRONG  %s: %s' % (what, 'still playing' if want else 'still paused'))

    for n in range(6):                                          # within the first three seconds
        press(0x72, True, 'F3, %d. press after the start' % (2 * n + 1)); press(0x72, False, 'F3, %d. press after the start' % (2 * n + 2)); time.sleep(.3)
    for name, k in (('F3', 0x72), ('Pause', 0x13)):
        for gap in (0, .05, .1, .2, .4, .8):
            before = net.paused(); key(k); time.sleep(gap); key(k); time.sleep(.4)
            if net.paused() != before: bad += 1; print('WRONG  %s twice, %.2f s apart: one of them did nothing' % (name, gap)); press(k, before, name)
    if not s.alive(): bad += 1; print('WRONG  the game ended')
print('pause keys: %s' % ('FAIL' if bad else 'ok'))
sys.exit(1 if bad else 0)
