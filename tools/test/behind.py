"""The game started while another program holds the front, as when the player clicks elsewhere
meanwhile. The mod has to take the focus then, and Windows does not tell the game about the first
switch to another program: the pause menu must open all the same.
usage: behind.py [exe] [folder with the dlls]"""
import subprocess
import sys
import tkinter
from gamelib import *

if sys.argv[1:] == ['window']:
    # a program of its own in front, which lets no other one there
    t = tkinter.Tk(); t.geometry('600x300+60+60'); t.attributes('-topmost', True); t.update()
    user.WindowFromPoint.restype = user.GetForegroundWindow.restype = C.c_void_p
    whose = lambda w: (p := C.c_ulong(), user.GetWindowThreadProcessId(C.c_void_p(w), C.byref(p)))[0].value
    at = t.winfo_rootx() + 300, t.winfo_rooty() + 150
    user.SetCursorPos(*at); time.sleep(.1)
    if whose(user.WindowFromPoint(C.c_longlong(at[1] << 32 | at[0]))) == os.getpid():
        for flag in (2, 4): user.mouse_event(flag, 0, 0, 0, 0); time.sleep(.05)
    t.update(); time.sleep(.2); t.attributes('-topmost', False); t.update()
    print(int(whose(user.GetForegroundWindow()) == os.getpid() and user.LockSetForegroundWindow(1)), flush=True)
    end = time.time() + 40
    while time.time() < end: t.update(); time.sleep(.02)
    sys.exit()

exe = next((a for a in sys.argv[1:] if a.lower().endswith('.exe')), 'battlegrounds_x1.exe')
dlls = next((a for a in sys.argv[1:] if not a.lower().endswith('.exe')), None)
bad = []


def check(what, ok):
    print(('ok    ' if ok else 'WRONG ') + what)
    if not ok: bad.append(what)


other = subprocess.Popen([sys.executable, __file__, 'window'], stdout=subprocess.PIPE, text=True)
try:
    if other.stdout.readline().strip() != '1': sys.exit('the other window did not get the front')
    with Session(exe=exe, dlls=dlls) as s:
        s.wait_log('focus at start: ', 5)
        focus = re.search(r'focus at start: (.*)', s.log()).group(1)
        check('the game took the focus (%s)' % focus, focus.startswith('ok') and 'attempt 0' not in focus)
        s.campaign(); move(SW // 2, SH // 2 - 200); time.sleep(.3)
        t = tkinter.Tk(); t.geometry('500x300+100+100'); t.update(); key(0x12); t.focus_force(); t.update(); time.sleep(.6)
        t.destroy(); time.sleep(.3); click(SW // 2, SH // 5); time.sleep(.6)
        now = re.findall(r'screen: (.*)', s.log())[-1].strip()
        check('the first switch away opens the menu, once (%s)' % now, now == 'Game Screen / Menu Dialog' and s.log().count('focus lost') == 1)
        key(0x1B); time.sleep(.6)
        now = re.findall(r'screen: (.*)', s.log())[-1].strip()
        check('playing on (%s)' % now, now == 'Game Screen')
finally:
    other.kill()
sys.exit(1 if bad else 0)
