"""The game's window when something outside changes: the desktop's resolution, the
player's own window size and place, closing it during the intro; and settings no
one would type.   usage: window.py [folder with the dlls] [frame|intro|odd]"""
import sys
from gamelib import *

parts = [a for a in sys.argv[1:] if a in ('frame', 'intro', 'odd')] or ['frame', 'intro', 'odd']
dlls = next((a for a in sys.argv[1:] if a not in parts), None)
user.PostMessageW.argtypes = (C.c_void_p, C.c_uint, C.c_size_t, C.c_ssize_t)
bad = []


def check(what, ok):
    print(('ok    ' if ok else 'WRONG ') + what, flush=True)
    if not ok: bad.append(what)


def rect(w):
    r = (C.c_long * 4)(); user.GetWindowRect(w, r); return tuple(r)


def place(w, x, y, cx, cy): user.SetWindowPos(w, None, x, y, cx, cy, 0x14); time.sleep(.3)


def window(s):
    """the game's own window, in front or not"""
    found = []
    @C.WINFUNCTYPE(C.c_int, C.c_void_p, C.c_void_p)
    def look(w, _):
        pid = C.c_ulong(); user.GetWindowThreadProcessId(C.c_void_p(w), C.byref(pid))
        if pid.value == s.p.pid and user.IsWindowVisible(C.c_void_p(w)): found.append(w)
        return 1
    user.EnumWindows(look, None)
    return C.c_void_p(found[0])


ini = os.path.join(GAME, 'SWGBModern.ini')
def frame(s):
    w = window(s); whole = rect(w)
    place(w, 0, 0, 1280, 720)                         # what a smaller desktop leaves behind
    user.PostMessageW(w, 0x7E, 32, SW | SH << 16); time.sleep(.6)
    check('the desktop changed: the window fills the screen again %s' % (rect(w),), rect(w) == whole)
    user.ShowWindow(w, 6); time.sleep(.5)             # minimized meanwhile: Windows restores it where it was
    p = (C.c_uint * 11)(44); user.GetWindowPlacement(w, p); p[7:11] = 0, 0, 1280, 720; p[2] = 7; user.SetWindowPlacement(w, p)
    user.PostMessageW(w, 0x7E, 32, SW | SH << 16); time.sleep(.3)
    check('... minimized meanwhile: it stays so', user.IsIconic(w))
    user.ShowWindow(w, 9); time.sleep(.8)
    check('... and fills the screen when it is back %s' % (rect(w),), rect(w) == whole)
    check('letters outside ASCII in the settings', 'monitor \u041c\u043e\u043d\u0456\u0442\u043e\u0440 not connected' in s.log())
    key(0x12, True); key(0x0D); key(0x12, False); time.sleep(.6)
    a = rect(w); check('Alt+Enter: a window %s' % (a,), a != whole)
    user.PostMessageW(w, 0x231, 0, 0); time.sleep(.1)
    place(w, 40, 60, 1000, 800)                       # as if dragged and resized
    user.PostMessageW(w, 0x232, 0, 0); time.sleep(.3)
    text_ = open(ini, encoding='utf-8').read()
    open(ini, 'w', encoding='utf-8').write(ini_with(text_, {'Display.Filter': 'nearest', 'Display.Mode': 'windowed'})); time.sleep(1.6)
    check('settings saved: it stays where the player put it %s' % (rect(w),), rect(w) == (40, 60, 1040, 860))
    text_ = open(ini, encoding='utf-8').read()
    open(ini, 'w', encoding='utf-8').write(ini_with(text_, {'Display.WindowWidth': 900, 'Display.WindowHeight': 700})); time.sleep(1.6)
    r = rect(w); check('a size typed into the settings counts %s' % (r,), 900 <= r[2] - r[0] < 960 and r[:2] != (40, 60))
    key(0x12, True); key(0x0D); key(0x12, False); time.sleep(.6)
    check('Alt+Enter: the whole screen again', rect(w) == whole)
    check('the game runs', s.alive())

def intro(s):
    playing = s.wait_log(r'video: playing', 10); time.sleep(1)
    user.PostMessageW(window(s), 0x10, 0, 0)          # the window's own Close
    end = time.time() + 8
    while time.time() < end and s.p.poll() is None: time.sleep(.1)
    check('closed during the intro: the program ends', playing and s.p.poll() is not None)

if 'frame' in parts:
    with Session(dlls=dlls, Display__Monitor='\u041c\u043e\u043d\u0456\u0442\u043e\u0440') as s: frame(s)
if 'intro' in parts:
    with Session(dlls=dlls, Video__PlayIntro=1) as s: intro(s)
odd = dict(Widescreen__SeamLeft=5000, Widescreen__SeamRight=-9, Widescreen__FillStripX=99999, Widescreen__FillStripW=0, Display__Monitor='\u0416' * 500,
           Audio__LatencyMs=-50, Display__MaxFPS=-3, Zoom__StepPct=9999)
for style in ('stretch', 'center') if 'odd' in parts else ():
    try:
        with Session(dlls=dlls, Widescreen__PanelStyle=style, **odd) as s:
            s.campaign(); time.sleep(1); grab().save('window_%s.png' % style); ok = s.alive()
    except (RuntimeError, OSError) as e:
        print('      ' + str(e)); ok = False
    check('settings out of range, panel style %s: a battle starts' % style, ok)
sys.exit(1 if bad else 0)
