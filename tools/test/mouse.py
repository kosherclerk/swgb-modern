"""The mouse lock: on in battles, menus and windows, and when paused. Off only in
other programs. With a second monitor the pointer is really pushed towards it.
usage: mouse.py [exe] [borderless|windowed]"""
import sys
import tkinter
from gamelib import *
from gamelib import _Input, _Mouse, _send

exe = sys.argv[1] if len(sys.argv) > 1 else 'battlegrounds_x1.exe'
mode = sys.argv[2] if len(sys.argv) > 2 else 'borderless'
two = user.GetSystemMetrics(80) > 1
vx, vy, vw, vh = (user.GetSystemMetrics(i) for i in (76, 77, 78, 79))
everything = (vx, vy, vx + vw, vy + vh)
bad = []


def check(what, ok):
    print(('ok    ' if ok else 'WRONG ') + what)
    if not ok: bad.append(what)


def clip():
    r = (C.c_long * 4)(); user.GetClipCursor(r); return tuple(r)


def pos():
    p = (C.c_long * 2)(); user.GetCursorPos(p); return tuple(p)


def push(dx, dy, n=40):
    """moves like a hand does, relative; SetCursorPos would hide what the lock does"""
    for _ in range(n):
        i = _Input(type=0); i.u.m = _Mouse(dx, dy, 0, 1, 0, None); _send(i); time.sleep(.004)


def free(): return clip() == everything


with Session(exe=exe, Debug__CameraTrace=1) as s:
    hwnd = C.c_void_p(user.GetForegroundWindow())
    def camera():
        """the map's position; Expanding Fronts has no trace: the picture instead, below the messages"""
        if 'x2' in exe: return zlib.crc32(grab(area[0] + 40, area[1] + (area[3] - area[1]) // 8, (area[2] - area[0]) // 2, (area[3] - area[1]) // 4).data)
        return open(os.path.join(GAME, 'camera.csv')).read().split('\n')[-2].split(',')[1:]
    def picture():
        r = (C.c_long * 4)(); user.GetClientRect(hwnd, r); p = (C.c_long * 2)(); user.ClientToScreen(hwnd, p)
        return p[0], p[1], p[0] + r[2], p[1] + r[3]
    time.sleep(.3); area = picture(); cx, cy = (area[0] + area[2]) // 2, (area[1] + area[3]) // 2 - 150
    away = 1 if vx + vw > area[2] else -1             # the side the other monitor is on
    def inside(c): return c[0] >= area[0] and c[1] >= area[1] and c[2] <= area[2] and c[3] <= area[3]
    def locked(): return inside(clip()) and not free()
    def pushed_out():
        move(cx, cy); push(away * 200, 0); time.sleep(.15); x, y = pos(); return not area[0] <= x < area[2]
    check('locked in the main menu', locked()); check('... the pointer stays on the game', not pushed_out())
    s.campaign(); time.sleep(.3)
    if mode == 'windowed':       # the menus' positions are for the whole screen: from here on
        key(0x12, True); key(0x0D); key(0x12, False); time.sleep(.8); print('      window', picture())
    area = picture(); cx, cy = (area[0] + area[2]) // 2, (area[1] + area[3]) // 2 - 150
    move(cx, cy); time.sleep(.3)
    check('locked while playing %s' % (clip(),), locked())
    check('pushed to the side: stays, at the edge', not pushed_out() and pos()[0] in (area[0], area[2] - 1))
    a = camera(); time.sleep(.5); check('... and the map scrolls there', camera() != a)
    move(cx, cy)
    user.ClipCursor(None); time.sleep(.3); check('a lost lock comes back', not free())
    for name, k in (('F3', 0x72), ('the Pause key', 0x13)):
        key(k); time.sleep(.4); check('locked when paused with ' + name, locked()); check('... the pointer stays on the game', not pushed_out())
        move(cx, cy); key(k); time.sleep(.4); check('locked when it goes on', locked())
    key(0x79); time.sleep(.7); check('locked with the game menu open', locked()); check('... the pointer stays on the game', not pushed_out())
    a = camera(); time.sleep(.5); check('... and the map does not scroll', camera() == a)
    move(cx, cy); key(0x1B); time.sleep(.6); check('locked after closing it', locked())
    t = tkinter.Tk(); t.geometry('500x300+%d+%d' % (area[0] + 60, area[1] + 60)); t.update()
    key(0x12); t.focus_force(); t.update(); time.sleep(.5)
    check('free in another program', free())
    if two: check('... the pointer reaches the other monitor', pushed_out()); move(cx, cy)
    mine = (area[0] + 100, area[1] + 100, area[0] + 300, area[1] + 200)
    r = (C.c_long * 4)(*mine); user.ClipCursor(r); time.sleep(.4)
    check("another program's own lock is left alone", clip() == mine); user.ClipCursor(None)
    t.destroy(); time.sleep(.4); move(cx, cy)
    click(cx, area[1] + (area[3] - area[1]) // 5); time.sleep(.5)
    check('back in the game, menu open: locked', locked())
    key(0x1B); time.sleep(.6); check('playing on: locked', locked())
    check('the game runs', s.alive())
time.sleep(.3); check('free after the game ended', free())
sys.exit(1 if bad else 0)
