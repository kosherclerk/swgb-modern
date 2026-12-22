"""A graphics driver that crashes while the game starts must not end every start:
the game is ended right after the renderer began, twice; the third start must use
another renderer and work, the fourth too, and a new choice brings the first back."""
import os
import subprocess
import sys
import time

from gamelib import GAME, Session, ini_with

START, LOG, INI = (os.path.join(GAME, f) for f in ('SWGBModern.start', 'SWGBModern.log', 'SWGBModern.ini'))
bad = []


def start(s, crash):
    """starts the game again; returns the renderer it uses"""
    if s.p.poll() is None: s.p.kill()
    s.p.wait(); time.sleep(.3)
    if os.path.exists(LOG): os.remove(LOG)
    s.p = subprocess.Popen([os.path.join(GAME, s.exe), 'NOSTARTUP'], cwd=GAME)
    s.wait_log('Renderer: using', 15) if not crash else None
    end = time.time() + 15
    while time.time() < end:
        text = open(LOG, encoding='utf-8', errors='replace').read() if os.path.exists(LOG) else ''
        if 'Renderer: using' in text: break
        time.sleep(.005)
    if crash: s.p.kill()
    else: s.wait_log('screen: Main Menu', 15); time.sleep(3)
    return text.split('Renderer: using ')[1].splitlines()[0]


with Session() as s:
    time.sleep(3)
    if os.path.exists(START): bad.append('entry left after a good start')
    first = start(s, True)
    again = start(s, True)
    if again != first: bad.append('left out after one crash')
    third = start(s, False)
    if third.split(' (')[0] == first or not s.alive(): bad.append('not left out after two crashes')
    fourth = start(s, False)
    if fourth != third: bad.append('tried again at once')
    s.p.kill(); s.p.wait()
    text = ini_with(open(INI, encoding='utf-8').read(), {'Display.Renderer': 'd3d11'})
    open(INI, 'w', encoding='utf-8').write(text)
    chosen = start(s, False)
    if chosen != 'Direct3D 11': bad.append('a new choice is not used')
    print('starts: %s, %s, then %s, %s; chosen: %s' % (first, again, third, fourth, chosen))
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
