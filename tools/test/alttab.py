"""Switching to another program as a player does it: Alt+Tab with Alt held for a moment, quickly,
and with the Windows key. The game menu has to be open each time, and the battle has to stand still.
usage: alttab.py [exe] [folder with the dlls] [-v: show the log lines]"""
import subprocess
import sys
import tkinter
from gamelib import *
from netstate import Net

ALT, TAB, WIN, ESC, F3 = 0x12, 0x09, 0x5B, 0x1B, 0x72      # WIN: the Windows key
if sys.argv[1:] == ['window']:
    # the program to go to: clicked once, so that it is the last one used before the game
    t = tkinter.Tk(); t.title('another program'); t.geometry('600x300+60+60'); t.attributes('-topmost', True); t.update()
    user.SetCursorPos(t.winfo_rootx() + 300, t.winfo_rooty() + 150); time.sleep(.2); t.update()
    for flag in (2, 4): user.mouse_event(flag, 0, 0, 0, 0); time.sleep(.05)
    t.update(); time.sleep(.2); t.attributes('-topmost', False); t.update()
    # Windows refuses the game the focus at first then, as when a player clicks elsewhere while it starts.
    # The mod got it in a way that left the game out of Alt+Tab, up to test build 14
    user.LockSetForegroundWindow(1); print('up', flush=True)
    end = time.time() + 90
    while time.time() < end: t.update(); time.sleep(.02)
    sys.exit()

args = [a for a in sys.argv[1:] if a != '-v']
exe = next((a for a in args if a.lower().endswith('.exe')), 'battlegrounds_x1.exe')
dlls = next((a for a in args if not a.lower().endswith('.exe')), None)
user.GetForegroundWindow.restype = C.c_void_p
bad = []


def check(what, ok):
    print(('ok    ' if ok else 'WRONG ') + what)
    if not ok: bad.append(what)


def press(vk, down):                                         # goes to whatever is in front
    user.keybd_event(vk, user.MapVirtualKeyW(vk, 0), 0 if down else 2, 0); time.sleep(.04)


def alt_tab(hold):
    press(ALT, True); press(TAB, True); press(TAB, False); time.sleep(hold); press(ALT, False)


def windows_key():
    for _ in range(2): press(WIN, True); press(WIN, False); time.sleep(.8)      # the Start menu, open and closed


def front():
    pid = C.c_ulong(); user.GetWindowThreadProcessId(C.c_void_p(user.GetForegroundWindow()), C.byref(pid)); return pid.value


def program():
    """the program in front and the kind of its window, for the report: its title is nobody's business"""
    kernel.OpenProcess.restype = C.c_void_p; h = kernel.OpenProcess(0x1000, 0, front()); path, size = C.create_unicode_buffer(400), C.c_ulong(400)
    if h: kernel.QueryFullProcessImageNameW(C.c_void_p(h), 0, path, C.byref(size)); kernel.CloseHandle(C.c_void_p(h))
    kind = C.create_unicode_buffer(100); user.GetClassNameW(C.c_void_p(user.GetForegroundWindow()), kind, 100)
    return '%s, %s' % (os.path.basename(path.value), kind.value)


def let_go():
    """A run that was ended in the middle leaves its keys pressed, for the whole PC: no game after it gets any text"""
    for vk in (TAB, ALT, WIN):
        if user.GetAsyncKeyState(vk) & 0x8000: press(vk, False)


let_go()
other = subprocess.Popen([sys.executable, __file__, 'window'], stdout=subprocess.PIPE, text=True)
try:
    other.stdout.readline()
    with Session(exe=exe, dlls=dlls) as s:
        focus = re.search(r'focus at start: (ok.*)', s.log()); check('the game had to ask twice for the focus (%s)' % (focus and focus.group(1)), focus and 'attempt 0' not in focus.group(1))
        s.campaign(); net = Net(s.p._handle, 'x1' not in exe and 'x2' not in exe)
        world = lambda: net.u(net.u(net.at) + 0x420)
        clock = lambda: net.u(world() + 0x10)
        screen = lambda: re.findall(r'screen: (.*)', s.log())[-1].strip()
        for how, name, go in (('Alt+Tab, Alt held for a second', 'slow', lambda: alt_tab(1)), ('a quick Alt+Tab', 'quick', lambda: alt_tab(.05)),
                              ('the Windows key', 'key', windows_key)):
            move(SW // 2, SH // 2 - 200); a = clock(); time.sleep(.6); b = clock()
            check('%s: playing before (%s, %d ms in 600)' % (how, screen(), b - a), screen() == 'Game Screen' and b > a)
            go(); time.sleep(1); away = front() != s.p.pid; where = program(); a = clock(); time.sleep(.8); b = clock()
            grab().save('alttab_%s_away.png' % name)
            check('%s: the battle stands still while away (%d ms in 800, in front: %s)' % (how, b - a, where if away else 'the game'), b == a)
            if away: alt_tab(.05); time.sleep(1)
            if front() != s.p.pid: print('      not back in the game, in front: ' + program())
            grab().save('alttab_%s_back.png' % name)
            a = clock(); time.sleep(.6); b = clock()
            check('%s: the menu is open back in the game (%s, %d ms in 600)' % (how, screen(), b - a), screen() == 'Game Screen / Menu Dialog' and b == a)
            if screen() != 'Game Screen': key(ESC); time.sleep(.8)
            a = clock(); time.sleep(.6); b = clock()
            check('%s: the battle goes on when the menu is closed (%s, %d ms in 600)' % (how, screen(), b - a), screen() == 'Game Screen' and b > a)
        # paused by the player: it has to stay so, and no menu is needed
        key(F3); time.sleep(.5); alt_tab(.05); time.sleep(1); alt_tab(.05); time.sleep(1)
        if screen() != 'Game Screen': key(ESC); time.sleep(.8)
        a = clock(); time.sleep(.6); b = clock()
        check('paused with F3 before: still paused after the switch (%s, %d ms in 600)' % (screen(), b - a), b == a)
        key(F3); time.sleep(.5); a = clock(); time.sleep(.6); b = clock()
        check('... and F3 lets it go on (%d ms in 600)' % (b - a), b > a)
        if bad or '-v' in sys.argv: print('\n'.join('      ' + l for l in s.log().splitlines() if re.search(r'focus|screen: |front', l)))
finally:
    let_go(); other.kill()
sys.exit(1 if bad else 0)
