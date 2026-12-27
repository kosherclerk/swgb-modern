"""The bottom panel of every civilization: 6 in the base game, 8 in Clone Campaigns, 15 in Expanding
Fronts, which has panels of its own for more than half of them. Each must be widened, with no pink
around it (what the engine leaves where no picture is). Every battle is the same mission, started
again with another civilization's panel. The large size matters: above 1600x1200 the engine chose
another set of numbers. Below 1024 lines it chose a smaller panel, which stayed small: these sizes
are checked with the panel of the mission alone.
usage: panels.py [program.exe] [folder with another build's DLLs]"""
import netstate
from gamelib import *

exe = program(); dlls = sys.argv[1] if len(sys.argv) > 1 else None
CIV, IS = (0x4FC6D9, '8a9561010000') if exe.lower() == 'battlegrounds.exe' else (0x4FDB50, '8a9761010000')     # mov dl,[..+161h]: the civilization, for the number of the panel
SIZES = ((1920, 1080, range(1, 16)), (2560, 1440, (1, 9, 10, 11, 15))) if 'x2' in exe.lower() else ((1920, 1080, (1, 6)), (2560, 1440, range(1, 9 if 'x1' in exe.lower() else 7)))
SMALL = (1280, 720), (1366, 768), (1600, 900), (1706, 960)
bad = []


def pink(p): return sum(1 for v in memoryview(p.data).cast('I') if abs((v >> 16 & 255) - 212) < 8 and abs((v >> 8 & 255) - 56) < 8 and abs((v & 255) - 204) < 8)


for w, h, civs in SIZES:
    with Session(exe=exe, dlls=dlls, Display__GameWidth=w, Display__GameHeight=h) as s:
        s.campaign(); n = netstate.Net(s.p._handle); seen = {}
        if n.read(CIV, 6) != bytes.fromhex(IS): sys.exit('other code at %x' % CIV)
        for civ in civs:
            n.write(CIV, bytes([0xB2, civ, 0x90, 0x90, 0x90, 0x90])); at = len(s.log())
            key(0x79); s.screen('Game Screen / Menu Dialog'); s.pause_menu('restart'); time.sleep(.6); key(0x0D)
            end = time.time() + 15
            while time.time() < end and 'Game Screen / Objective Dialog' not in s.log()[at:]: time.sleep(.05)
            key(0x0D); s.screen('Game Screen', 3); time.sleep(.3)
            p = grab(0, SH * 3 // 4, SW, SH // 4); p.save('panel_%d_%02d.png' % (w, civ))
            made = 'panel slp %d -> fitted' % (51140 + civ) in s.log(); same = [c for c, q in seen.items() if q == p.crop(0, SH // 8, SW // 5, SH // 8).data]
            seen[civ] = p.crop(0, SH // 8, SW // 5, SH // 8).data; wrong = pink(p)
            good = made and wrong < 500 and not same
            print('%s %dx%d civilization %2d: its own panel %s, pink pixels %d, same as %s' % ('ok   ' if good else 'WRONG', w, h, civ, made, wrong, same), flush=True)
            if not good: bad.append('%d at %d' % (civ, w))
        if not s.alive(): bad.append('the game closed')
for w, h in SMALL:
    with Session(exe=exe, dlls=dlls, Display__GameWidth=w, Display__GameHeight=h) as s:
        s.campaign(); time.sleep(.3); p = grab(); p.save('panel_%dx%d.png' % (w, h)); wrong = pink(p)
        made = re.search(r'panel slp \d+ -> fitted', s.log()) is not None
        print('%s %dx%d: widened %s, pink pixels %d' % ('ok   ' if made and wrong < 500 else 'WRONG', w, h, made, wrong), flush=True)
        if not made or wrong >= 500: bad.append('%dx%d' % (w, h))
sys.exit('FAIL  ' + ', '.join(bad)) if bad else print('ok')
