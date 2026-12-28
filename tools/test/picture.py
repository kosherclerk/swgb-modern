"""[General] Use=picture: with everything turned on in the settings, only the picture is the mod's.
usage: picture.py [battlegrounds_x1.exe | battlegrounds_x2.exe]"""
import glob
import os
import re
import sys
import time

from gamelib import GAME, Session, grab, program

exe = program()
ef = 'x2' in exe
failed = 0
mask = os.path.join(GAME, 'SaveGame', 'Autosave *.' + ('ga2' if ef else 'ga1'))
if glob.glob(mask): sys.exit('there are autosaves in the game folder already')


def check(ok, what, more=''):
    global failed
    failed += not ok
    print('%-4s %s%s' % ('ok' if ok else 'FAIL', what, '' if ok else ': %s' % (more,)), flush=True)


on = dict(Enhancements__HDText=1, Enhancements__SmoothFog=1, Zoom__Enabled=1, Fixes__GameFPS=60, Fixes__AutoSaveMinutes='0.05',
          Display__GameWidth=1920, Display__GameHeight=1080)
try:
    for use in ('everything', 'picture'):
        with Session(exe=exe, General__Use=use, **(dict(ef={'Resolution Patch Enabled': 1}) if ef else {}), **on) as s:
            s.campaign(); time.sleep(6)
            log = s.log(); everything = use == 'everything'
            grab().save('picture_%s%s.png' % (use, '_ef' * ef))
            def same(pattern, what): check(bool(re.search(pattern, log, re.M)) == everything, '%s: %s %s' % (use, what, 'on' if everything else 'off'), log[-1500:])
            check(('only for the picture' in log) != everything, use + ': said in the log')
            same(r'text layer \(HD text\)', 'HD text')
            same(r'smooth fog on', 'smooth fog')
            same(r'DirectSoundCreate, SWGB Modern', "the mod's sound")
            same(r'^(\[\d+\] )?autosave \d|autosave: ', 'autosave')
            if not ef: same(r'game 2\d\d\dx|game 1920x1080', 'widescreen')
            check(s.alive(), use + ': the game runs')
finally:
    for f in glob.glob(mask): os.remove(f)
print('ok' if not failed else '%d wrong' % failed)
sys.exit(failed != 0)
