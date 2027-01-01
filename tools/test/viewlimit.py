"""[Zoom] Camera without other players: a campaign and a single battle show as much of the map as a screen
of that size, from the first picture on, also after a menu; the scenario editor shows all it can.
usage: viewlimit.py [program] [own: Expanding Fronts with its own resolution patch] [folder with an older build's DLLs]"""
import sys
from gamelib import *
from netstate import Net

own = 'own' in sys.argv and not sys.argv.remove('own')
exe = program(); dlls = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else None
ef = 'x2' in exe; name_ = 'viewlimit%s%s_' % ('_ef' * ef, '_own' * own)
failed = 0


def check(what, ok, more=''):
    global failed
    failed += not ok
    print('%-4s %s%s' % ('ok' if ok else 'FAIL', what, '' if ok else ': %s' % (more,)), flush=True)


def limits(s): return re.findall(r'zoom: (limited view|no limit)(?:, (\d+)%-(\d+)%)?', s.log())


def seen(s):
    """pixels of the battlefield that are shown, and the same for a screen of 1366x768"""
    if not limits(s): return 0, 1
    log = s.log(); w, h = map(int, re.findall(r"zoom: (?:display|the game's own size) (\d+)x(\d+)", log)[-1])
    panel = int((re.findall(r'with a panel of (\d+)', log) or [250])[-1])
    kind, least, _ = limits(s)[-1]
    # Expanding Fronts' own panel for that size has 200 lines, see Area() in camera.cpp
    return w * (h - panel) / (int(least) / 100) ** 2 if kind == 'limited view' else 0, 1366 * (768 - (200 if ef else 250))


def unlike(a, b):
    """share of the battlefield's pixels that differ (every 7th, not where texts and the pointer are)"""
    at = [(x, y) for y in range(SH // 6, SH * 3 // 5, 7) for x in range(SW // 10, SW * 9 // 10, 7)]
    return sum(sum(abs(p - q) for p, q in zip(a.at(x, y), b.at(x, y))) > 24 for x, y in at) / len(at)


def same(kind, what, start, name):
    now = grab(); now.save(name_ + kind + name + '.png'); share = unlike(start, now)
    check('%s: %s' % (kind, what), share < .02, '%.1f%% of the pixels differ' % (share * 100))


def dark(p):
    at = [(x, y) for y in range(SH // 6, SH * 3 // 5, 7) for x in [*range(SW // 50, SW // 12, 7), *range(SW * 11 // 12, SW * 49 // 50, 7)]]
    return sum(sum(p.at(x, y)) < 12 for x, y in at) / len(at)


def battle(s, kind):
    move(SW // 2, SH // 20)
    net = Net(s.p._handle, 'x1' not in exe and not ef)
    for n in range(3):                                                      # F3: nothing moves
        key(0x72); time.sleep(1)
        if net.paused(): break
        print('     F3 number %d did not pause the battle' % (n + 1))
    check('%s: paused for the comparison' % kind, net.paused())
    now, want = seen(s); start = grab(); start.save(name_ + kind + '.png')
    check('%s: as much of the map as with 1366x768 (%d of %d pixels)' % (kind, now, want), .97 < now / want < 1.03, s.log()[-900:])
    for n in range(3): wheel(-1); time.sleep(.3)
    time.sleep(.8); same(kind, 'not further out', start, '_wheel')
    key(0x79); time.sleep(1.2); menu = grab(); menu.save(name_ + kind + '_menu.png')
    # a new battle is black where nobody has been, and the menu shows more of that
    if kind == 'campaign': check(kind + ': the menu hides nothing', dark(menu) < dark(start) + .25, (dark(menu), dark(start)))
    key(0x1B); time.sleep(1.2); same(kind, 'the same view after the menu', start, '_after')


more = dict(ef={'Resolution Patch Enabled': 1}) if own else dict(Display__GameWidth=1920, Display__GameHeight=1080)
with Session(exe=exe, dlls=dlls, Zoom__Camera='1366x768', Zoom__CameraForAll=0, Zoom__Enabled=0, **more) as s:
    s.campaign(); battle(s, 'campaign')
    if not own:                                                             # its menu is elsewhere, and the editor is the same as without
        key(0x79); time.sleep(.8); s.pause_menu('quit'); time.sleep(.7); key(0x0D); s.screen('Achievements Screen', 6)
        for at, to in (((708, 515), 'Game Mission Dialog'), ((91, 27), 'Campaign Game Screen'), ((91, 27), 'Main Menu')): time.sleep(.5); s.menu(*at); s.screen(to, 6)
        s.player(); s.menu(299, 565); time.sleep(1.5); s.menu(600, 113)            # Scenario Editor, Create Scenario
        if s.screen('Scenario Editor Screen', 15): time.sleep(1); check('scenario editor: no limit', limits(s)[-1][0] == 'no limit', limits(s)); grab().save(name_ + 'editor.png')
        else: check('the editor opens', False, re.findall('screen: .*', s.log())[-4:]); grab().save(name_ + 'editor.png')
    check('nothing was said in the chat', 'camera: like a screen' not in s.log())
    check('the game runs', s.alive())
with Session(exe=exe, dlls=dlls, Zoom__Camera='1366x768', Zoom__CameraForAll=1, Zoom__Enabled=1, Zoom__MaxOut=60, Zoom__Start=60, Enhancements__HDText=1, Enhancements__SmoothFog=1, **more) as s:
    s.player(); s.menu(600, 228 if '_x' in exe else 170)
    check('battle settings', s.screen('MP Setup Screen', 10))
    s.menu(119, 566); s.wait_log('screen: Game Screen', 40); s.screen('Game Screen', 10); time.sleep(2); battle(s, 'single battle')
sys.exit(1 if failed else print('ok'))
