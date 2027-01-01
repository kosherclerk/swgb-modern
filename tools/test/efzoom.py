"""Zoom in Expanding Fronts while its own resolution patch is on: the wheel zooms
in, the panel stays as it is, a click hits what is under the cursor, a menu leaves
the view as it is, and it never zooms out further than EF draws.
usage: efzoom.py battlegrounds_x2.exe [HD text 0|1] [folder with another build's DLLs]"""
import sys
import time

from gamelib import SH, SW, Session, click, grab, key, move, program, wheel

exe = program()
hd = int(sys.argv[1]) if len(sys.argv) > 1 else 0
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print('%-4s %s' % ('ok' if ok else 'FAIL', what), flush=True)


def part(x0, y0, x1, y1): return grab(int(SW * x0), int(SH * y0), int(SW * (x1 - x0)), int(SH * (y1 - y0)))
def field(): return part(.1, .05, .9, .7)
def info(): return part(.17, .80, .64, .97)      # what is selected
def buttons(): return part(.945, .80, 1, .97)


def same(a, b):
    """units and water move, the ground doesn't"""
    n = a.w * a.h
    return sum(a.data[i * 4:i * 4 + 3] == b.data[i * 4:i * 4 + 3] for i in range(0, n, 7)) / (n / 7)


def turn(steps):
    move(SW // 2, SH // 2)
    for _ in range(abs(steps)): wheel(1 if steps > 0 else -1); time.sleep(.3)
    time.sleep(.6)


# the nearest building, and where it is after zooming around the middle of the battlefield (568 of 768 lines)
near = .242, .43
def zoomed(x, y, z): middle = 568 / 768 / 2; return .5 + (x - .5) * z, middle + (y - middle) * z
def choose(x, y): click(SW * x, SH * y); time.sleep(.5); move(SW // 2, SH // 2); time.sleep(.3); return info()


with Session(exe=exe, dlls=sys.argv[2] if len(sys.argv) > 2 else None, ef={'Resolution Patch Enabled': 1},
             Enhancements__HDText=hd, Enhancements__SmoothFog=1, Zoom__Enabled=1, Zoom__MaxOut=70, Zoom__MaxIn=150) as s:
    s.campaign(); move(SW // 2, SH // 2); time.sleep(.4)
    check('zoom: display' not in s.log(), "the size is EF's own")
    full, panel, nothing = field(), buttons(), info()
    building = choose(*near)
    check(same(building, nothing) < .99, 'a building is selected')
    turn(-4); check(same(field(), full) > .7, 'zooming out stops at 100%')
    turn(6); close = field(); grab().save('efzoom.png')
    check(same(close, full) < .5, 'the wheel zooms in')
    check(same(buttons(), panel) > .99, 'the panel stays as it is')
    choose(.62, .36)
    check(same(choose(*zoomed(*near, 1.5)), building) > .99, 'zoomed in: a click selects what is under the cursor')
    key(0x79); time.sleep(1); side = part(.1, .05, .3, .7); check(same(side, close.crop(0, 0, side.w, side.h)) > .6, 'game menu: still zoomed in'); grab().save('efzoom_menu.png')
    key(0x1B); time.sleep(1); check(same(field(), close) > .6, '... closed: zoomed in as before')
    turn(-8); check(same(field(), full) > .7, 'back at 100%')
    check(s.alive(), 'no crash')
sys.exit(1 if failed else 0)
