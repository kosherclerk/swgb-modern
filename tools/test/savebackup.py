"""Saving over a saved game keeps the old version, byte for byte, and only as many
as [Fixes] SaveBackups says; the launcher's part lists them and puts one back.
usage: savebackup.py [program] [folder with another build's DLLs]"""
import sys
from gamelib import *

exe = program(); ef = 'x2' in exe
kind = 'ga2' if ef else 'ga1' if 'x1' in exe else 'gax'
saves, backups = os.path.join(GAME, 'SaveGame'), os.path.join(GAME, 'SWGBModern', 'save backups')
mine = os.path.join(saves, 'keepme.' + kind)
data = lambda f: open(f, 'rb').read()
kept = lambda: sorted(glob.glob(os.path.join(backups, '*')))
bad = []


def save(s):
    was = os.path.getmtime(mine) if os.path.exists(mine) else 0
    key(0x79); s.screen('Game Screen / Menu Dialog')
    click(1936 * SW / 3840, (882 if ef else 916) * SH / 2160)
    if not s.screen('Save Game Screen'): raise RuntimeError('no Save Game screen')
    time.sleep(.3)
    edge = grab(int(SW * .97), SH // 3, SW // 50, SH // 4)       # right of the list: only the background
    if max(max(edge.at(x, y)) for x in range(0, edge.w, 4) for y in range(0, edge.h, 4)) < 40: bad.append('the background of Save Game does not fill the screen'); grab(0, 0, SW, SH).save('savebackup_screen.png')
    if not typing(): raise RuntimeError('the name line did not get the focus')
    text('KEEPME'); key(0x0D); time.sleep(.5)
    if not s.screen('Game Screen', .3): grab().save('savebackup_ask.png'); key(0x0D)      # asks before it overwrites
    s.screen('Game Screen')
    end = time.time() + 5
    while time.time() < end and not (os.path.exists(mine) and os.path.getmtime(mine) > was): time.sleep(.1)
    time.sleep(1.2)                                     # the names have seconds
    return data(mine)


if os.path.exists(mine) or os.path.exists(backups): sys.exit('there is a saved game of this test, or a backup, already')
try:
    with Session(exe=exe, dlls=sys.argv[1] if len(sys.argv) > 1 else None, Fixes__SaveBackups=2) as s:
        if kind == 'gax': s.player(); s.menu(600, 172); time.sleep(1); s.menu(119, 566); s.wait_log(r'game (?!800x600)\d+x\d+ ->', 25); time.sleep(1.5)
        else: s.campaign()
        versions = []
        for n in range(4):
            versions.append(save(s))
            want = versions[max(0, n - 2):n]
            if [data(f) for f in kept()] != want: bad.append('save %d: %d backups, not the %d versions before' % (n + 1, len(kept()), len(want)))
        if len(set(versions)) < 4: bad.append('the saves are the same')
        print(exe, [os.path.basename(f) for f in kept()], [len(v) for v in versions])
        if not s.alive(): bad.append('the game closed')
    if WINE: print('restoring is left out: the launcher\'s part needs .NET')
    elif not bad:
        launcher('restore', GAME, os.path.basename(kept()[0]))
        if data(mine) != versions[1]: bad.append('the launcher did not put the version back')
        if versions[3] not in [data(f) for f in kept()]: bad.append('restoring lost the current version')
finally:
    if os.path.exists(mine): os.remove(mine)
    for f in kept(): os.remove(f)
    if os.path.exists(backups): os.rmdir(backups)
if bad: sys.exit('FAIL  ' + '; '.join(bad))
print('ok')
