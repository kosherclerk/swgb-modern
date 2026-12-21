"""Pictures of the real game for a look by eye: starts it with the given
settings, plays a few standard situations and saves screenshots to %TEMP%/swgbm-test.
usage: look.py <tag> [Section.Key=value ...] [--do fog,tip,score,zoom,f10,chat]"""
import sys
import time

from gamelib import OUT, SH, SW, Session, grab, key, move, text, wheel

args = sys.argv[1:]
do = 'fog,tip,score,zoom,f10'
if '--do' in args:
    i = args.index('--do'); do = args[i + 1]; del args[i:i + 2]
tag = args[0]
cfg = dict(a.split('=', 1) for a in args[1:])


def snap(name):
    print(grab().save('%s_%s.png' % (tag, name)))


with Session(**{k.replace('.', '__'): v for k, v in cfg.items()}) as s:
    s.campaign()
    s.briefing.save(tag + '_briefing.png')
    mid = (SW // 2, SH // 2 - 200)
    if 'fog' in do:
        move(SW - 1, SH // 2); time.sleep(.7); move(*mid); time.sleep(.2); move(SW // 2, 0); time.sleep(.25); move(*mid); time.sleep(.4); snap('scrolled')
    if 'score' in do:
        key(0x73); time.sleep(.6); snap('score')                       # F4
    if 'chat' in do:
        key(0x0D); time.sleep(.3); text('HELLO THERE'); key(0x0D); time.sleep(.5); snap('chat')
    if 'tip' in do:
        move(*s.game(1650, 975)); time.sleep(1.2); snap('tip'); move(*mid); time.sleep(.3)
    if 'zoom' in do:
        for n in range(4): wheel(-1); time.sleep(.12)
        time.sleep(.5); snap('zoomout')
        for n in range(9): wheel(1); time.sleep(.3)
        time.sleep(.4); snap('zoomin')
    if 'f10' in do:
        key(0x79); time.sleep(.8); snap('f10'); key(0x1B); time.sleep(.6); snap('f10closed')
    open(OUT + '/log.txt', 'w').write(s.log())
    print('alive:', s.alive())
