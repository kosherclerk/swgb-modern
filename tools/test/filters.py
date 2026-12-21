"""The same scene through every upscaling filter, for comparing by eye.
usage: filters.py <tag> [game height] [filter[:sharpness] ...] -> <tag>_<filter>.png"""
import os
import sys
import time

from gamelib import GAME, OUT, SH, SW, Session, grab, ini_with, move

tag, height = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 1080
filters = sys.argv[3:] or ['nearest', 'sharp', 'bilinear', 'bicubic', 'lanczos', 'fsr:0', 'fsr:50', 'fsr:100', 'xbrfsr']
ini = os.path.join(GAME, 'SWGBModern.ini')


def use(f):
    name, _, sharp = f.partition(':')
    text = ini_with(open(ini, encoding='utf-8').read(), {'Display.Filter': name, 'Display.Sharpness': sharp or 50})
    open(ini + '.new', 'w', encoding='utf-8').write(text)
    for _ in range(20):
        try: os.replace(ini + '.new', ini); break
        except PermissionError: time.sleep(.05)
    time.sleep(1.1)


with Session(Display__GameWidth=height * 16 // 9, Display__GameHeight=height) as s:
    for f in filters if '--menu' in os.environ.get('FILTERS', '') else []:
        use(f); grab().save('%s_menu_%s.png' % (tag, f.replace(':', '')))
    s.campaign(); move(SW // 2, SH - 200); time.sleep(.5)     # not on the edge: that scrolls
    for f in filters:
        use(f); grab().save('%s_%s.png' % (tag, f.replace(':', '')))
    print('alive:', s.alive(), 'screen', SW, SH, 'in', OUT)
