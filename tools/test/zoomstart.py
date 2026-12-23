"""[Zoom] Start: a battle begins zoomed out, menus show the view at 100%, and
afterwards it is the same view again, pixel by pixel. The wheel comes back to it
although Start lies between two notches.
usage: zoomstart.py [program]"""
import sys
from gamelib import *

exe = program()
bad = []


def different(a, b):
    """share of the battlefield's pixels that differ (every 7th, not where texts and the pointer are)"""
    n = d = 0
    for y in range(SH // 6, SH * 2 // 3, 7):
        for x in range(SW // 10, SW * 9 // 10, 7):
            n += 1; d += sum(abs(p - q) for p, q in zip(a.at(x, y), b.at(x, y))) > 24
    return d / n


with Session(exe=exe, Zoom__Enabled=1, Zoom__MaxOut=45, Zoom__Start=53) as s:
    s.campaign(); move(SW // 2, SH // 20)
    key(0x72); time.sleep(1); start = grab(); start.save('zoomstart_1.png')             # F3: nothing moves
    key(0x79); time.sleep(1.2); menu = grab(); menu.save('zoomstart_2.png')
    key(0x1B); time.sleep(1.2); again = grab()
    for n in range(3): wheel(1); time.sleep(.35)
    time.sleep(.6); closer = grab()
    for n in range(3): wheel(-1); time.sleep(.35)
    time.sleep(.8); back = grab(); back.save('zoomstart_3.png')
    r = [round(different(start, p), 3) for p in (menu, again, closer, back)]
    print(exe, 'different from the start: in the menu %s, after it %s, three notches closer %s, three back %s' % tuple(r))
    if r[0] < .1: bad.append('the battle did not start zoomed out')
    if r[1] > .01: bad.append('another view after the menu')
    if r[2] < .1: bad.append('the wheel did nothing')
    if r[3] > .01: bad.append('the wheel does not come back to the start')
    # a second battle after one that rested close to the ground
    for n in range(3): wheel(1); time.sleep(.35)
    time.sleep(2); key(0x79); time.sleep(.8); s.pause_menu('restart'); time.sleep(.8); key(0x0D)
    s.settle(8); key(0x0D); time.sleep(1); move(SW // 2, SH // 20)
    for n in range(3): wheel(-1); time.sleep(.35)
    key(0x72); time.sleep(2.2); second = grab(); second.save('zoomstart_4.png')
    print('second battle, zoomed out: different from the start %.3f' % different(start, second))
    if different(start, second) > .05: bad.append('the second battle does not zoom out')
    if not s.alive(): bad.append('the game closed')
if bad: sys.exit('FAIL  ' + '; '.join(bad))
print('ok')
