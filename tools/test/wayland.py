"""Leaving the game on Wayland, where Wine sends no WM_ACTIVATEAPP. The mod reads it from two
other messages (see window.cpp); here they are sent as Wine 11.23 does it, on Windows. The menu
has to open and the battle has to stand still, once the player is really away.
usage: wayland.py [exe] [folder with the dlls]"""
import sys
from gamelib import *
from netstate import Net

exe = next((a for a in sys.argv[1:] if a.lower().endswith('.exe')), 'battlegrounds_x1.exe')
dlls = next((a for a in sys.argv[1:] if not a.lower().endswith('.exe')), None)
IME_NOTIFY, IME_TEXT, LANGUAGE, F10, ESC, F3 = 0x282, 0x10, 0x50, 0x79, 0x1B, 0x72
os.environ['SWGBM_WAYLAND'] = '1'
bad = []
user.GetForegroundWindow.restype = C.c_void_p


def check(what, ok):
    print(('ok    ' if ok else 'WRONG ') + what)
    if not ok: bad.append(what)


with Session(exe=exe, dlls=dlls) as s:
    s.campaign(); net = Net(s.p._handle, 'x1' not in exe and 'x2' not in exe)
    top = Agent.main() if BACKGROUND else user.GetForegroundWindow()
    of = C.windll.imm32.ImmGetDefaultIMEWnd; of.restype = C.c_void_p; ime = of(C.c_void_p(top))
    if not ime: sys.exit('no window for input methods')
    leave = lambda: user.PostMessageW(C.c_void_p(ime), IME_NOTIFY, IME_TEXT, 1)
    back = lambda: [user.PostMessageW(C.c_void_p(top), LANGUAGE, 0, 0x04090409) for _ in range(2)]
    clock = lambda: net.u(net.u(net.u(net.at) + 0x420) + 0x10)
    screen = lambda: re.findall(r'screen: (.*)', s.log())[-1].strip()

    def runs(seconds=.6):
        a = clock(); time.sleep(seconds); return clock() - a

    check('a battle is played (%s)' % screen(), screen() == 'Game Screen' and runs() > 0)
    leave(); time.sleep(.4)
    check('away: the battle stands still', runs() == 0)
    time.sleep(1.2); check('... and stays so', runs() == 0)
    back(); time.sleep(.6)
    check('back: the menu is open, the battle stands still (%s)' % screen(), screen() == 'Game Screen / Menu Dialog' and runs() == 0)
    key(ESC); time.sleep(.6)
    check('the menu closed: it goes on (%s)' % screen(), screen() == 'Game Screen' and runs() > 0)
    leave(); time.sleep(.01); back(); time.sleep(.5)
    check('away for a moment only: nothing happens (%s)' % screen(), screen() == 'Game Screen' and runs() > 0)
    leave(); back(); leave(); time.sleep(.4)                 # a quick Alt+Tab
    check('away, back and away again: the battle stands still', runs() == 0)
    back(); time.sleep(.6); check('... with the menu (%s)' % screen(), screen() == 'Game Screen / Menu Dialog' and runs() == 0)
    key(ESC); time.sleep(.6)
    last = lambda: re.findall(r'Wayland: (.*)', s.log())[-1].strip()
    leave(); time.sleep(.9); back(); time.sleep(.002); leave(); time.sleep(.5)      # Alt held: back and away again when it is let go
    check('Alt held for a second: still away (%s)' % last(), last() == 'the player went to another program' and runs() == 0)
    back(); time.sleep(.6); check('... and back, with the menu (%s, %s)' % (last(), screen()), last() == 'back in the game' and screen() == 'Game Screen / Menu Dialog' and runs() == 0)
    leave(); time.sleep(.4); back(); time.sleep(.4)
    check('away with the menu open: it stays (%s)' % screen(), screen() == 'Game Screen / Menu Dialog' and runs() == 0)
    key(ESC); time.sleep(.6); back(); time.sleep(.3)          # another keyboard layout chosen
    check('another keyboard layout: nothing happens (%s)' % screen(), screen() == 'Game Screen' and runs() > 0)
    if bad: print('\n'.join('      ' + l for l in s.log().splitlines() if re.search('Wayland|focus|screen: |front|back in', l)))
sys.exit(1 if bad else 0)
