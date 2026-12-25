"""Screens that are not at 60 Hz: does each picture of a battle show something new, and does the
game run as fast as ever? The rate comes from [Display] MaxFPS, so one screen does for all.
usage: rate.py [folder with another build's DLLs]"""
import netstate
from gamelib import *

DLLS = sys.argv[1] if len(sys.argv) > 1 else None
ok = True
for hz, shown in ((60, 60), (75, 75), (144, 72)):
    with Session(dlls=DLLS, Display__MaxFPS=hz, Display__VSync=0) as s:
        s.campaign(); time.sleep(2)
        n = netstate.Net(s.p._handle); world = n.u(n.u(n.at) + 0x420)
        clock = lambda: (time.perf_counter(), n.u(world + 0x10), struct.unpack('<f', n.read(world + 0x24, 4))[0])
        a = clock(); time.sleep(11); b = clock()
        speed = (b[1] - a[1]) / 1000 / (b[0] - a[0]) / b[2]
        new = float(re.findall(r'\(([\d.]+) with new content', s.log())[-1])
    good = new > shown * .9 and .97 < speed < 1.03
    ok &= good
    print('%s %3d Hz: %.1f new pictures per second, at least %.0f; game time per second %.3f' % ('ok   ' if good else 'WRONG', hz, new, shown * .9, speed), flush=True)
sys.exit(not ok)
