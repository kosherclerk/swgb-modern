"""Autosave: writes its files in turn while a battle runs, not while it is
paused, and the game can load them again without saving at once.
usage: autosave.py [program] [battlefield frame rate]"""
import glob, sys
from gamelib import *

fps = int(sys.argv.pop()) if sys.argv[-1].isdigit() else 60
exe = program()
kind = 'ga2' if 'x2' in exe else 'ga1' if 'x1' in exe else 'gax'
mask = os.path.join(GAME, 'SaveGame', 'Autosave *.' + kind)
bad = []


def saves(s): return len(re.findall(r'autosave \d+, game time', s.log()))


if glob.glob(mask): sys.exit('there are autosaves in the game folder already')
try:
    with Session(exe=exe, Fixes__AutoSaveMinutes=0.1, Fixes__AutoSaveFiles=2, Fixes__GameFPS=fps) as s:       # every 6 seconds
        if kind == 'gax':
            s.player(); s.menu(600, 172); time.sleep(1); s.menu(119, 566); s.wait_log(r'game (?!800x600)\d+x\d+ ->', 25)
        else: s.campaign()
        end = time.time() + 32; seen = []
        while time.time() < end and saves(s) < 3:
            n = saves(s); time.sleep(.05)
            if saves(s) > n: grab().save('autosave_%s_%d.png' % (kind, n)); seen.append(sorted(os.path.basename(f) for f in glob.glob(mask)))
        time.sleep(1.5)
        files = sorted(glob.glob(mask))
        print(exe, saves(s), 'saves,', [(os.path.basename(f), os.path.getsize(f)) for f in files])
        if saves(s) < 3: bad.append('only %d saves in half a minute' % saves(s))
        if len(files) != 2: bad.append('%d files instead of 2' % len(files))
        if [n for n in re.findall(r'autosave (\d+), game', s.log())][:3] != ['1', '2', '1']: bad.append('not written in turn')
        key(0x72); time.sleep(1); n = saves(s)                      # F3
        time.sleep(7)
        if saves(s) > n: bad.append('saved while paused')
        key(0x72); time.sleep(.5)
        grab().save('autosave_%s_end.png' % kind)
        if not s.alive(): bad.append('the game closed')
finally:
    for f in glob.glob(mask): os.remove(f)
if bad: sys.exit('FAIL  ' + '; '.join(bad))
print('ok')
