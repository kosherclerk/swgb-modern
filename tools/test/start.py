"""The game's first start on a PC: without a saved processor speed it measured one
for 5 seconds before its window came. Also: everything written is in the logs folder.
usage: start.py [exe] [folder with the dlls]"""
import os
import sys
os.environ.setdefault('SWGB_BESIDE', '1')           # the agent hides the saved speed
os.environ['SWGBM_FIRST_START'] = '1'
from gamelib import *

exe = next((a for a in sys.argv[1:] if a.lower().endswith('.exe')), 'battlegrounds_x1.exe')
dlls = next((a for a in sys.argv[1:] if os.path.isdir(a)), None)
bad, more = [], {}
if exe.startswith('Battle') and not dlls:           # as for a copy of the game on the Mods tab
    import gamelib
    away = os.path.join(GAME, 'other logs'); os.makedirs(away, exist_ok=True)
    more['Debug__LogFolder'] = os.path.abspath(away); gamelib.logged = lambda name: os.path.join(away, name)


def loose():
    """what versions before 2.0.4 wrote beside the game; a copy of the game can hold some of it already"""
    dumps = os.path.join(GAME, 'CrashDumps')
    files = [os.path.join(GAME, f) for f in ('SWGBModern.log', 'SWGBModern.previous.log')] + ([os.path.join(dumps, f) for f in os.listdir(dumps)] if os.path.isdir(dumps) else [])
    return {os.path.relpath(f, GAME): os.path.getmtime(f) for f in files if os.path.exists(f)}


before = loose()
with Session(exe=exe, dlls=dlls, **more) as s:
    log = s.log()
    at = lambda text: int(re.search(r'\[ *(\d+)\][^\n]*' + text, log).group(1))
    wait = at('top-level window') - at('ddraw loaded')
    print('window after %d ms; %s' % (wait, (re.findall('processor speed: .*', log) or ['no line about the processor'])[0]))
    if wait > (3000 if 'x2' in exe else 1500): bad.append('the window comes late')
    if not s.alive(): bad.append('ended')
    new = {f: t for f, t in loose().items() if before.get(f) != t}
    if not dlls and new: bad.append('outside the logs folder: %s' % sorted(new))
if more:
    if os.listdir(away) != ['SWGBModern.log']: bad.append('in the other folder: %s' % os.listdir(away))
    shutil.rmtree(away)
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
