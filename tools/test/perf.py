"""CPU cost in the real game: CPU cycles per second of the whole process, on a
fixed campaign map, camera still and scrolling. Compares builds and settings in
one go, alternating them so a busy PC affects all alike.
usage: perf.py [--dlls folder] [Section.Key=value ...] [-- more settings ...]
  each group of settings (separated by --) is one variant; --dlls adds the same
  variants with the ddraw.dll/dsound.dll of another build."""
import ctypes as C
import os
import sys
import time

from gamelib import SH, SW, Session, move

k32 = C.windll.kernel32
k32.OpenProcess.restype = C.c_void_p


def cycles(pid):
    h = C.c_void_p(k32.OpenProcess(0x1000, False, pid)); n = C.c_ulonglong()
    k32.QueryProcessCycleTime(h, C.byref(n)); k32.CloseHandle(h)
    return n.value


def rate(pid, seconds):
    a, t = cycles(pid), time.perf_counter()
    time.sleep(seconds)
    return (cycles(pid) - a) / (time.perf_counter() - t) / 1e6


args, dlls, groups = sys.argv[1:], None, [{}]
while args:
    a = args.pop(0)
    if a == '--dlls': dlls = os.path.abspath(args.pop(0))
    elif a == '--': groups.append({})
    else: k, v = a.split('=', 1); groups[-1][k.replace('.', '__')] = v
variants = [(g, None) for g in groups] + ([(g, dlls) for g in groups] if dlls else [])
print('%-60s %12s %12s   (million CPU cycles per second)' % ('', 'still', 'scrolling'))
for g, folder in variants:
    with Session(dlls=folder, **g) as s:
        s.campaign()
        move(SW // 2, SH // 2 - 200); time.sleep(1)
        still = min(rate(s.p.pid, 2.5) for _ in range(2))
        total, n = 0, 0
        for side in (SW - 1, 0, SW - 1, 0):
            move(side, SH // 2 - 100); time.sleep(.15); total += rate(s.p.pid, 1.0); n += 1
        name = ('old ' if folder else 'new ') + ' '.join('%s=%s' % (k.split('__')[1], v) for k, v in g.items())
        print('%-60s %12.0f %12.0f' % (name, still, total / n), flush=True)
