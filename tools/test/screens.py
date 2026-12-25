"""Focus and screen changes: focus at start, the game menu on switching away,
the loading screen, the way out of a mission.
usage: screens.py [exe] [zoom 0|1]"""
import sys
import tkinter
from gamelib import *

exe = sys.argv[1] if len(sys.argv) > 1 else 'battlegrounds_x1.exe'
zoom = int(sys.argv[2]) if len(sys.argv) > 2 else 0
bad = []


def check(what, ok):
    print(('ok    ' if ok else 'WRONG ') + what)
    if not ok: bad.append(what)


def away():
    """another program comes to the front for a moment"""
    t = tkinter.Tk(); t.geometry('500x300+100+100'); t.update()
    key(0x12); t.focus_force(); t.update(); time.sleep(.6)
    t.destroy(); time.sleep(.3)
    click(SW // 2, SH // 5); time.sleep(.6)          # back; the click lands beside the menu


def screen(s): return re.findall(r'screen: (.*)', s.log())[-1].strip()


with Session(exe=exe, Zoom__Enabled=zoom) as s:
    check('the game has the focus at start', 'focus at start: ok' in s.log())
    s.campaign(); move(SW // 2, SH // 2 - 200); time.sleep(.3)
    check('on the battlefield (%s)' % screen(s), screen(s) == 'Game Screen')
    away(); check('switching away opens the menu (%s)' % screen(s), screen(s) == 'Game Screen / Menu Dialog')
    if bad: print('\n'.join('      ' + l for l in s.log().splitlines()[-25:]))
    away(); check('... and leaves an open menu alone (%s)' % screen(s), screen(s) == 'Game Screen / Menu Dialog' and s.log().count('focus lost') == 1)
    s.pause_menu('restart'); time.sleep(.8)                # Restart
    with Film(384, 216) as f:
        key(0x0D); time.sleep(2.5)
    # the loading screen: the menus' 4:3 picture, black beside it
    shots = [p for t, p in f.shots]
    side = lambda p: max(max(p.crop(0, 0, 18, 216).data[i::4]) for i in range(3)) + max(max(p.crop(366, 0, 18, 216).data[i::4]) for i in range(3))
    lit = lambda p, x: sum(p.at(x, y)[2] for y in range(0, 216, 3)) / 72
    centred = [p for p in shots if side(p) == 0 and lit(p, 70) > 25 and lit(p, 314) > 25]
    if 'x2' not in exe:                              # Expanding Fronts has a wide one
        check('the loading screen is centred (%d pictures)' % len(centred), len(centred) > 0)
    if centred: centred[len(centred) // 2].save('loading_%s%d.png' % (exe[-6:-4], zoom))
    s.settle(3); key(0x0D); time.sleep(.6)
    key(0x79); time.sleep(.7); s.pause_menu('quit'); time.sleep(.8)       # Quit Current Game
    with Film(384, 216) as f:
        key(0x0D); time.sleep(2)
    dark = [t for t, p in f.shots if max(p.data[0::16]) < 12]
    after = [t for t, p in f.shots if dark and t > dark[0] and max(p.data[0::16]) > 60]
    took = after[0] - dark[0] if after else 9
    check('mission to score screen: black for %.2f s' % took, took < (.6 if 'x2' in exe else .35))
    check('the game runs', s.alive())
sys.exit(1 if bad else 0)
