"""No step between the menus may freeze the game: battle settings, a battle,
its score, the main menu, a campaign mission.
usage: menus.py [exe] [folder with an older build]"""
import sys
import threading
from gamelib import *

exe, dlls = sys.argv[1] if len(sys.argv) > 1 else 'battlegrounds_x1.exe', sys.argv[2] if len(sys.argv) > 2 else None
LIMIT = .6
bad = []


class Pulse:
    """longest time the game's window did not answer"""
    def __init__(self, hwnd):
        self.hwnd, self.worst, self.end = C.c_void_p(hwnd), 0, False
        self.thread = threading.Thread(target=self.run); self.thread.start()

    def run(self):
        while not self.end:
            t = time.time(); r = C.c_size_t()
            user.SendMessageTimeoutW(self.hwnd, 0, 0, 0, 0, 8000, C.byref(r))
            self.worst = max(self.worst, time.time() - t); time.sleep(.01)


def screens(s): return re.findall(r'screen: (.*)', s.log())


def step(s, name, do, to):
    """do() must lead to the screen `to`, with no longer freeze than LIMIT"""
    n = len(screens(s)); p = Pulse(Agent.main() if BACKGROUND else user.GetForegroundWindow()); do()
    end = time.time() + 6
    while to not in screens(s)[n:] and time.time() < end: time.sleep(.05)
    time.sleep(.5); p.end = True; p.thread.join()
    ok = to in screens(s)[n:] and p.worst < LIMIT
    print('%s %s: %.2f s%s' % ('ok    ' if ok else 'WRONG ', name, p.worst, '' if to in screens(s)[n:] else ', got ' + ' > '.join(screens(s)[n:])))
    if not ok:
        bad.append(name)
        print('      ' + '\n      '.join(s.log().splitlines()[-14:]))      # what the mod saw meanwhile


user.GetForegroundWindow.restype = C.c_void_p
with Session(exe=exe, dlls=dlls) as s:
    s.settle(3, .8); s.player()
    standard = (600, 228) if '_x' in exe else (600, 170)
    single = lambda: (s.menu(364, 214), s.settle(2, .4))
    quit_ = lambda: (key(0x79), time.sleep(.7), s.pause_menu('quit'), time.sleep(.7))
    step(s, 'to battle settings', lambda: s.menu(*standard), 'MP Setup Screen')
    step(s, 'back to main menu', lambda: s.menu(298, 568), 'Main Menu')
    single(); step(s, 'to battle settings again', lambda: s.menu(*standard), 'MP Setup Screen')
    t = time.time(); s.menu(119, 566); s.wait_log('screen: Game Screen', 25); t = time.time() - t; time.sleep(1.5)
    print('%s battle starts after the click: %.2f s' % ('ok    ' if t < 4 else 'WRONG ', t))      # the original plays 6-9 s of music first
    if t >= 4: bad.append('battle start')
    quit_(); step(s, 'battle to score', lambda: key(0x0D), 'Achievements Screen')
    step(s, 'score to main menu', lambda: s.menu(708, 515), 'Main Menu')
    single(); step(s, 'to battle settings after a battle', lambda: s.menu(*standard), 'MP Setup Screen')
    step(s, 'back to main menu after a battle', lambda: s.menu(298, 568), 'Main Menu')
    s.campaign(); quit_(); step(s, 'mission to score', lambda: key(0x0D), 'Achievements Screen')
    step(s, 'score to missions', lambda: s.menu(708, 515), 'Game Mission Dialog')
    step(s, 'missions to campaigns', lambda: s.menu(91, 27), 'Campaign Game Screen')
    step(s, 'campaigns to main menu', lambda: s.menu(91, 27), 'Main Menu')
    if not s.alive(): bad.append('ended')
sys.exit(1 if bad else 0)
