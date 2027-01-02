"""Under Wine on Linux, on the screen, with Wine's own pointer and keys: every renderer
starts and draws, the window covers the whole monitor in the menu and in a battle,
the mouse lock, Alt+Enter, and quitting.
usage: onwine.py [folder with the dlls] [renderers...]"""
import sys
from gamelib import *
from netstate import Net

args = sys.argv[1:]
dlls = args.pop(0) if args and os.path.isdir(args[0]) else None
names = args or ['d3d11', 'opengl', 'vulkan', 'd3d12', 'd3d10', 'software']
bad = []


def check(name, what, ok):
    print('%s %s: %s' % ('ok    ' if ok else 'WRONG ', name, what), flush=True)
    if not ok:
        bad.append(name + ': ' + what)
        if what == 'a battle': print('      ' + ' > '.join(re.findall(r'\[ *(\d+\] screen: .*)', open(logged('SWGBModern.log'), errors='replace').read())))


def window(pid):
    found = []
    @C.WINFUNCTYPE(C.c_int, C.c_void_p, C.c_void_p)
    def look(w, _):
        p = C.c_ulong(); user.GetWindowThreadProcessId(C.c_void_p(w), C.byref(p))
        if p.value == pid and user.IsWindowVisible(C.c_void_p(w)): found.append(w)
        return 1
    user.EnumWindows(look, None)
    return max(found, key=lambda w: (rect(w)[2] - rect(w)[0]) * (rect(w)[3] - rect(w)[1])) if found else None


def rect(w): r = (C.c_long * 4)(); user.GetWindowRect(C.c_void_p(w), r); return tuple(r)
def clip(): r = (C.c_long * 4)(); user.GetClipCursor(r); return tuple(r)
def camera(): return open(os.path.join(GAME, 'camera.csv')).read().split('\n')[-2].split(',')[1:]


def settles(get, want, limit=4):
    """the value once it is the wanted one, else the last"""
    end = time.time() + limit
    while (v := get()) != want and time.time() < end: time.sleep(.1)
    return v


whole = (0, 0, SW, SH)
# Quitting from the menu saves that the mission was played, and the game asks other questions next time.
players = {f: open(os.path.join(GAME, f), 'rb').read() for f in os.listdir(GAME) if f.lower().startswith('player.nf')}
for name in names:
    try:
        with Session(dlls=dlls, Display__Renderer=name, Debug__CameraTrace=1) as s:
            check(name, 'the main menu', s.wait_log('screen: Main Menu', 15))
            used = re.findall('Renderer: using (.*)', s.log())[-1]
            check(name, 'used: ' + used, 'fallback' not in used and s.log().count('Renderer: using') == 1)
            w = window(s.p.pid)
            r = settles(lambda: rect(w), whole); check(name, 'the menu covers the monitor %s' % (r,), r == whole)
            check(name, 'it has the focus', user.GetForegroundWindow() == w)
            def kept(where): r = settles(clip, whole); check(name, '%s: the pointer is kept on it %s' % (where, r), r == whole or SW == user.GetSystemMetrics(78))
            kept('the main menu')
            s.campaign(); check(name, 'a battle', s.screen('Game Screen', 3))
            r = settles(lambda: rect(w), whole); check(name, '... covers the monitor %s' % (r,), r == whole)
            kept('a battle')
            move(SW // 2, SH // 2 - 200); time.sleep(.5)
            a = camera(); move(SW - 1, SH // 2 - 100); time.sleep(.8); move(SW // 2, SH // 2 - 200); check(name, 'the edge scrolls the map', camera() != a)
            time.sleep(.3); a = camera(); key(0x25, True); time.sleep(.6); key(0x25, False); check(name, 'an arrow key does too', camera() != a)
            time.sleep(.5); a = camera(); time.sleep(1); check(name, 'then it stands still', camera() == a)
            net = Net(s.p._handle)
            # Half a second between presses: on X11, quick Pause presses made with SendInput get lost, and it is
            # not known why. Those of the desktop all count, 80 ms apart. pausekey.py tests quick ones.
            for what, k in (('F3', 0x72), ('the Pause key', 0x13)):
                for n, paused in ((1, True), (2, False)) * 2:
                    key(k); check(name, '%s, press %d: %s' % (what, n, 'paused' if paused else 'playing'), settles(net.paused, paused, 2) == paused); time.sleep(.5)
            key(0x12, True); key(0x0D); key(0x12, False); time.sleep(1.5)
            r = rect(w); check(name, 'Alt+Enter: a window %s' % (r,), r != whole)
            key(0x12, True); key(0x0D); key(0x12, False)
            r = settles(lambda: rect(w), whole); check(name, '... and back %s' % (r,), r == whole)
            key(0x79); time.sleep(.7); kept('the game menu'); s.pause_menu('quit'); time.sleep(.7); key(0x0D); s.screen('Achievements Screen', 6)
            s.menu(708, 515); s.screen('Game Mission Dialog', 5); s.menu(91, 27); s.screen('Campaign Game Screen', 5); s.menu(91, 27)
            check(name, 'back in the main menu', s.screen('Main Menu', 5))
            r = settles(lambda: rect(w), whole); check(name, '... which covers the monitor %s' % (r,), r == whole)
            s.menu(54, 567); end = time.time() + 8                  # Exit
            while s.p.poll() is None and time.time() < end: time.sleep(.1)
            errors = re.findall('.*(?:CRASH|present failed).*', s.log())
            check(name, 'quits by itself after %.1f s, no errors %s' % (time.time() - end + 8, errors), s.p.poll() is not None and not errors)
            asked = s.log().count('asking again')
            if asked: print('      asked for the whole monitor again %d times' % asked)
    except (RuntimeError, OSError, IndexError, ValueError, TypeError) as e:
        check(name, '%s: %s' % (type(e).__name__, e), False)
    for f in os.listdir(GAME):              # a new player as well
        if f.lower().startswith('player.nf') and f not in players: os.remove(os.path.join(GAME, f))
    for f, data in players.items(): open(os.path.join(GAME, f), 'wb').write(data)
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
