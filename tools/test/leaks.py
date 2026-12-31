"""Plays the same mission again and again and compares what the game has open in the main menu:
handles, objects of the screen and of windows, and memory. Nothing of it may grow from battle to battle, except for files: the game itself never closes a
search in a folder (docs/GameEngine.md), so they are only shown.
usage: leaks.py [exe] [battles] [folder with other dlls] [Section__Key=value ...]"""
import collections
import msvcrt
import sys
from ctypes import wintypes as W
from gamelib import *

args = [a for a in sys.argv[1:] if '=' not in a]
exe = next((a for a in args if a.lower().endswith('.exe')), 'battlegrounds_x1.exe')
rounds = int(next((a for a in args if a.isdigit()), 6))
asked, first, MB = rounds, 1, 5          # what was asked for; the first battle that counts; most memory per battle
dlls = next((a for a in args if os.path.isdir(a)), None)
cfg = dict(Enhancements__HDText=1, Enhancements__SmoothFog=1, Zoom__Enabled=1)
cfg.update(a.split('=', 1) for a in sys.argv[1:] if '=' in a)


class Memory(C.Structure):
    _fields_ = [('cb', W.DWORD), ('faults', W.DWORD)] + [(n, C.c_size_t) for n in ('peak', 'working', 'a', 'b', 'c', 'd', 'pagefile', 'peakpage', 'private')]


def kinds(process):
    """how many handles of each kind a process has, by the number Windows gives the kind; and each handle's kind"""
    size = 1 << 20
    if WINE:                        # has no list of them, only their number
        n = W.DWORD()
        if not kernel.GetProcessHandleCount(process, C.byref(n)): raise OSError('no number of handles')
        return collections.Counter({0: n.value}), {}
    while True:
        b = C.create_string_buffer(size); r = C.WinDLL('ntdll').NtQueryInformationProcess(process, 51, b, size, None)
        if not r: break
        size *= 2
        if size > 1 << 26: raise OSError('no list of handles: %x' % (r & 0xFFFFFFFF))
    each = {}
    for i in range(struct.unpack_from('<Q', b)[0]):
        handle, _, _, _, kind = struct.unpack_from('<QQQII', b, 16 + 40 * i); each[handle] = kind
    return collections.Counter(each.values()), each


with open(__file__) as f: FILE = kinds(C.c_void_p(-1))[1].get(msvcrt.get_osfhandle(f.fileno()))


def opened(s):
    h = C.c_void_p(int(s.p._handle)); m = Memory(); m.cb = C.sizeof(m)
    all_ = kinds(h)[0]; kernel.K32GetProcessMemoryInfo(h, C.byref(m), m.cb)
    return sum(all_.values()) - all_[FILE], user.GetGuiResources(h, 0), user.GetGuiResources(h, 1), m.private >> 20, all_[FILE]


bad, seen = [], []


def usual(seen):
    """the step from battle to battle in the middle of all steps, for each number"""
    steps = [[b - a for a, b in zip(x, y)] for x, y in zip(seen, seen[1:])]
    return [sorted(s)[len(s) // 2] for s in zip(*steps)]


with Session(exe=exe, dlls=dlls, **cfg) as s:
    s.settle(3, .8)
    n = 0
    while n < rounds:
        s.campaign()
        if 'Quick Message' in re.findall('screen: (.*)', s.log())[-1]: key(0x1B); time.sleep(.5)      # Enter closed the Objectives and opened the chat
        for side in (0, SW - 1): move(side, SH // 2); time.sleep(.6)          # the view scrolls
        move(SW // 2, SH // 2); key(0x79); time.sleep(.7); s.pause_menu('quit'); time.sleep(.7); key(0x0D)
        if not s.screen('Achievements Screen', 8): bad.append('no score after battle %d' % (n + 1)); break
        s.menu(708, 515); s.screen('Game Mission Dialog'); s.menu(91, 27); s.screen('Campaign Game Screen'); s.menu(91, 27)
        if not s.screen('Main Menu'): bad.append('no main menu after battle %d' % (n + 1)); break
        time.sleep(1); seen.append(opened(s))
        print('battle %d: %d handles, %d GDI, %d windows, %d MB, %d files' % (n + 1, *seen[-1]), flush=True)
        n += 1
        # Memory also jumps by up to 90 MB once or twice, and stays there. Two such jumps in six battles look like
        # growth: more battles decide, without the first ones. What really grows, grows in those too.
        if n == rounds == asked >= 4 and usual(seen[1:])[3] > MB: rounds += asked; first = asked - 1; print('memory grew: more battles', flush=True)
    if not s.alive(): bad.append('ended')
# The first battle loads what stays. The usual step counts, not the average: beside many other
# games, memory once grew by 86 MB in a single step and never again (probably the graphics driver).
# WIN32.dll, the CD music of GOG's versions, leaves up to four handles (threads, events) per battle.
if len(seen) >= 4:
    per = usual(seen[first:])
    print('usually for each battle: %+d handles, %+d GDI, %+d windows, %+d MB, %+d files' % tuple(per))
    for what, grows, most in zip(('handles', 'GDI objects', 'windows', 'memory'), per, (5, 1, 1, MB)):
        if grows > most: bad.append('more %s from battle to battle' % what)
    if seen[-1][3] - seen[1][3] > 150: bad.append('%d MB more memory' % (seen[-1][3] - seen[1][3]))
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
