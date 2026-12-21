"""GPU load (3D engine, % as Windows counts it) of each upscaling filter while
the camera scrolls, i.e. with a new picture every frame.   usage: gpu.py [filter ...]"""
import os
import subprocess
import sys
import threading
import time

from gamelib import GAME, SH, SW, Session, ini_with, move

ini = os.path.join(GAME, 'SWGBModern.ini')
with Session() as s:
    s.campaign()
    stop = threading.Event()

    def scroll():
        side = 0
        while not stop.is_set():
            side ^= 1; move((SW - 1) * side, SH // 2 - 100); time.sleep(.6)
    threading.Thread(target=scroll).start()
    try:
        for f in sys.argv[1:] or ['nearest', 'sharp', 'bilinear', 'bicubic', 'lanczos', 'fsr', 'xbrfsr']:
            text = ini_with(open(ini, encoding='utf-8').read(), {'Display.Filter': f})
            open(ini + '.new', 'w', encoding='utf-8').write(text); os.replace(ini + '.new', ini); time.sleep(1.5)
            c = "(Get-Counter '\\GPU Engine(pid_%d*engtype_3D)\\Utilization Percentage' -SampleInterval 1 -MaxSamples 3).CounterSamples | Measure-Object CookedValue -Sum | %% { $_.Sum / 3 }" % s.p.pid
            r = subprocess.run(['powershell', '-NoProfile', '-Command', c], capture_output=True, text=True)
            print('%-9s %s %%' % (f, r.stdout.strip()[:5] or r.stderr[:200]), flush=True)
    finally:
        stop.set(); time.sleep(.7)
