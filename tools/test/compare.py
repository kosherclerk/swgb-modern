"""The mod next to another DirectDraw wrapper (cnc-ddraw) in the real game: same
executable, campaign map, game resolution and output size, nearest filter.
Columns: CPU in % of one core and in million cycles per second (independent of the
clock speed), GPU 3D load, memory, and how many different pictures per second reach
the screen while the camera moves.
usage: compare.py <folder with cnc-ddraw's ddraw.dll and ddraw.ini> [rounds]"""
import ctypes as C
import subprocess
import sys
import time
import zlib
from statistics import median

from gamelib import SH, SW, Session, grab, key, move

k32 = C.windll.kernel32
k32.OpenProcess.restype = C.c_void_p
LEFT, UP, RIGHT, DOWN = 0x25, 0x26, 0x27, 0x28

# what a plain wrapper gives: the original's picture, camera, redraw rate and sound
PLAIN = dict(Display__GameWidth=0, Display__GameHeight=0, Display__Filter='nearest', Fixes__Widescreen=0, Fixes__GameFPS=20,
             Fixes__MinimapRefreshMs=333, Fixes__SmoothScroll=0, Fixes__IdleCPU=0, Audio__Enabled=0)
SMOOTH = dict(PLAIN, Fixes__GameFPS=60, Fixes__MinimapRefreshMs=100, Fixes__SmoothScroll=1, Fixes__IdleCPU=1, Audio__Enabled=1)
WIDE = dict(SMOOTH, Display__GameWidth=1920, Display__GameHeight=1080, Fixes__Widescreen=1)
# cnc-ddraw: its defaults except for the filter (its default is bicubic), and with its game speed limiter
VARIANTS = [('cnc-ddraw', dict(d3d9_filter=0)),
            ('cnc-ddraw, limited to 60 ticks', dict(d3d9_filter=0, maxgameticks=60)),
            ('mod, plain like cnc-ddraw', PLAIN),
            ('mod, plain + idle fix', dict(PLAIN, Fixes__IdleCPU=1)),
            ('mod, 60 fps camera and units', SMOOTH),
            ('mod, 60 fps, widescreen', WIDE),
            ('mod, all enhancements', dict(WIDE, Display__Filter='fsr', Enhancements__HDText=1, Enhancements__SmoothFog=1, Zoom__Enabled=1))]


class Usage:
    def __init__(self, pid):
        self.h = C.c_void_p(k32.OpenProcess(0x1010, False, pid))

    def now(self):
        n, t = C.c_ulonglong(), [C.c_ulonglong() for _ in range(4)]
        k32.QueryProcessCycleTime(self.h, C.byref(n)); k32.GetProcessTimes(self.h, *map(C.byref, t))
        return n.value / 1e6, (t[2].value + t[3].value) / 1e7, time.perf_counter()

    def during(self, action):
        a = self.now(); action(); b = self.now(); s = b[2] - a[2]
        return (b[1] - a[1]) / s * 100, (b[0] - a[0]) / s

    def memory(self):
        class M(C.Structure): _fields_ = [('cb', C.c_ulong), ('faults', C.c_ulong)] + [(n, C.c_size_t) for n in ('peak', 'ws', 'a', 'b', 'c', 'd', 'e', 'f', 'private')]
        m = M(); m.cb = C.sizeof(m); k32.K32GetProcessMemoryInfo(self.h, C.byref(m), m.cb)
        return m.private / 2**20


def scroll(seconds, see=None):
    """back and forth over the same ground"""
    end = time.time() + seconds
    while time.time() < end:
        for k in (RIGHT, DOWN, LEFT, UP):
            key(k, True); t = time.time() + .5
            while time.time() < t:
                if see: see()
                else: time.sleep(.01)
            key(k, False)


def gpu(pid):
    c = r"(Get-Counter '\GPU Engine(pid_%d*engtype_3D)\Utilization Percentage' -SampleInterval 1 -MaxSamples 3).CounterSamples | Measure-Object CookedValue -Sum | %% { ($_.Sum / 3).ToString([cultureinfo]::InvariantCulture) }" % pid
    p = subprocess.Popen(['powershell', '-NoProfile', '-Command', c], stdout=subprocess.PIPE, text=True)
    while p.poll() is None: scroll(.1)
    try: return float(p.stdout.read().strip())
    except ValueError: return float('nan')


def measure(cfg, folder):
    with (Session(wrapper=folder, wrapper_ini=cfg) if 'd3d9_filter' in cfg else Session(**cfg)) as s:
        u = Usage(s.p.pid)
        time.sleep(1.5); move(SW // 2, SH - 8); menu = u.during(lambda: time.sleep(2))
        s.campaign(); move(SW // 2, SH // 2 - 200); time.sleep(1)
        still = u.during(lambda: time.sleep(3)); moving = u.during(lambda: scroll(4))
        seen = []
        def see(): seen.append(zlib.crc32(grab(SW // 2 - 200, SH // 4, 64, 64).data))
        t = time.time(); scroll(2, see); shown = sum(a != b for a, b in zip(seen, seen[1:])) / (time.time() - t)
        g = gpu(s.p.pid)
        if measure.pictures: grab().save('compare_%d.png' % measure.pictures); measure.pictures += 1
        if s.p.poll() is not None: raise RuntimeError('the game ended')
        return menu + still + moving + (g, u.memory(), shown)


measure.pictures = 1
if __name__ == '__main__':
    rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    results = {n: [] for n, _ in VARIANTS}
    for r in range(rounds):                     # one after another, so a busy PC affects all alike
        for name, cfg in VARIANTS:
            results[name].append(measure(cfg, sys.argv[1]))
        measure.pictures = 0
    print('%-32s %15s %15s %15s %6s %7s %9s' % ('', 'menu', 'battle, still', 'scrolling', 'GPU', 'memory', 'pictures'))
    print('%-32s' % '' + ' %7s %7s' % ('CPU %', 'Mcyc/s') * 3 + ' %6s %7s %9s' % ('%', 'MB', 'per s'))
    for name, rows in results.items():
        m = [median(c) for c in zip(*rows)]
        print('%-32s' % name + ''.join(' %7.1f %7.0f' % (m[i], m[i + 1]) for i in (0, 2, 4)) + ' %6.1f %7.0f %9.0f' % tuple(m[6:]), flush=True)
