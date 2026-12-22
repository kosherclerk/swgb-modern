"""Where the CPU time goes: runs the mod's sampling profiler ([Debug] Profile)
in the campaign map, still or scrolling, and lists the hottest places (ddraw.dll
addresses with function names).  usage: profile.py still|scroll [Section.Key=value ...]"""
import os
import re
import sys
import time
from collections import Counter

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from crashinfo import load_map
from gamelib import ROOT, SH, SW, Session, move
import bisect

cfg = dict(a.split('=', 1) for a in sys.argv[2:])
addrs, syms = load_map(os.path.join(ROOT, 'build', 'out', 'ddraw.map'))
with Session(Debug__Profile=1, **{k.replace('.', '__'): v for k, v in cfg.items()}) as s:
    s.campaign()
    end = time.time() + 21
    side = 0
    move(SW // 2, SH // 2 - 200)
    while time.time() < end:
        if sys.argv[1] == 'scroll':
            side ^= 1; move((SW - 1) * side, SH // 2 - 100)
        time.sleep(1)
    log = s.log()
last = {}
for m in re.finditer(r'profile thread (\d+) top: (.*)', log):
    last[m.group(1)] = m.group(2)
for tid, top in last.items():
    by_mod, by_fn = Counter(), Counter()
    for item in top.split():
        m = re.match(r'(.+)\+([0-9a-f]+):([\d.]+)%', item)
        if not m: continue
        mod, off, pct = m.group(1).lower(), int(m.group(2), 16), float(m.group(3))
        by_mod[mod] += pct
        name = '%s+%x' % (mod, off)
        if mod == 'ddraw.dll':
            name = syms[bisect.bisect_right(addrs, off) - 1][1].replace('(anonymous namespace)', '').split('(')[0][:60]
        elif mod.startswith('battlegrounds'):
            name = 'game %x' % (0x400000 + (off & ~0xff))
        by_fn[name] += pct
    waits = sum(v for k, v in by_mod.items() if k in ('ntdll.dll', 'win32u.dll'))
    if waits > 99: continue                     # an idle thread
    print('thread %s: %s' % (tid, ', '.join('%s %.0f%%' % kv for kv in by_mod.most_common(6))))
    for n, p in [kv for kv in by_fn.most_common(24) if not re.match('ntdll|win32u', kv[0])][:14]:
        print('   %5.1f%%  %s' % (p, n))
