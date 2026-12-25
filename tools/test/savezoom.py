"""With zoom on, Save Game must look and work exactly as without zoom: the same texts, buttons and question,
in the same places. Before, it was made for the larger picture of the game, and its texts were tiny.
The scenario editor too: its menu and its minimap were outside the part that is shown.
usage: savezoom.py [editor] [program] [HD text 0|1] [folder with an older build's DLLs]"""
import sys
from gamelib import *

editor = 'editor' in sys.argv and not sys.argv.remove('editor')
exe = program(); hd = int(sys.argv[1]) if len(sys.argv) > 1 else 1; dlls = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else None
bad = []


def unlike(a, b): return sum(1 for x, y in zip(memoryview(a.data).cast('I'), memoryview(b.data).cast('I')) if any(abs((x >> k & 255) - (y >> k & 255)) > 24 for k in (0, 8, 16)))


def files(): return sorted(f for f in os.listdir(os.path.join(GAME, 'SaveGame')) if f.lower().startswith('mesafe'))


def saves(s):
    key(0x79); s.screen('Game Screen / Menu Dialog'); time.sleep(.3)
    click(1936 * SW / 3840, (882 if 'x2' in exe else 916) * SH / 2160)
    if not s.screen('Save Game Screen'): raise RuntimeError('no Save Game')
    move(SW * .97, SH * .5); time.sleep(.6)


def steps(s, name):
    """pictures of the page; what does not work goes to bad"""
    out = {}
    s.campaign(); time.sleep(1); saves(s); out['empty'] = grab()
    text('MESAFE'); time.sleep(.3); click(.222 * SW, .948 * SH)                                # OK
    if not s.screen('Game Screen'): raise RuntimeError('OK did nothing')
    if not files(): bad.append(name + ': nothing was saved')
    time.sleep(1); saves(s); out['one game'] = grab()
    click(.4 * SW, .195 * SH); time.sleep(.3); click(.5 * SW, .948 * SH); s.screen('Save Game Screen / Cancel Dialog')      # its line, Delete
    move(SW * .97, SH * .5); time.sleep(.6); out['question'] = grab()
    click(.449 * SW, .523 * SH); time.sleep(1)                                                 # Yes
    if files(): bad.append(name + ': the game was not deleted')
    out['deleted'] = grab(); click(.788 * SW, .948 * SH)                                       # Cancel
    if not s.screen('Game Screen'): bad.append(name + ': Cancel did nothing')
    if not s.alive(): bad.append(name + ': the game closed')
    return out


def editor_steps(s, name):
    out = {}
    s.player(); s.menu(299, 565); time.sleep(1.5); s.menu(600, 113)                            # Scenario Editor, Create Scenario
    if not s.screen('Scenario Editor Screen', 15): raise RuntimeError('no editor')
    move(SW * .5, SH * .4); time.sleep(1.5); out['editor'] = grab()
    # with the pointer at an edge to the end of the map; then the minimap shows where that is
    for edge, at in (('right', (SW - 1, SH * .4)), ('bottom', (SW * .5, SH - 1)), ('left', (0, SH * .4)), ('top', (SW * .5, 0))):
        move(*at); time.sleep(.4); last, still, end = None, 0, time.time() + 25
        while still < 4 and time.time() < end:                                                 # the minimap stands still
            time.sleep(.3); now = bytes(grab(int(SW * .85), int(SH * .86), int(SW * .15), int(SH * .13)).data); still = still + 1 if now == last else 0; last = now
        move(SW * .5, SH * .4); time.sleep(.5); out[edge] = grab()
    if not unlike(out['right'], out['left']): bad.append(name + ': the view does not move')
    click(.985 * SW, .023 * SH); s.screen('Scenario Editor Screen / Scenario Menu Dialog', 3); move(SW * .97, SH * .5); time.sleep(.6); out['menu'] = grab()
    click(.5 * SW, .442 * SH); s.screen('Save Game Screen', 5); move(SW * .97, SH * .5); time.sleep(.6); out['save'] = grab()
    click(.788 * SW, .948 * SH)
    if not s.screen('Scenario Editor Screen'): bad.append(name + ': Cancel did nothing')
    return out


for f in files(): os.remove(os.path.join(GAME, 'SaveGame', f))
pictures = {}
for name, more in (('without zoom', {}), ('zoom out to 40%', dict(Zoom__Enabled=1, Zoom__MaxOut=40)), ('zoom out to 70%', dict(Zoom__Enabled=1, Zoom__MaxOut=70)))[:2 if editor else 3]:
    try:
        with Session(exe=exe, dlls=dlls, Enhancements__HDText=hd, **more) as s: pictures[name] = (editor_steps if editor else steps)(s, name)
    except RuntimeError as e: bad.append('%s: %s' % (name, e)); continue
    if 'without zoom' not in pictures: break
    for step, p in pictures[name].items():
        p.save('savezoom_%s%s_%s.png' % ('editor_' * editor, re.sub(r'\W+', '_', name), step.replace(' ', '_')))
        n = unlike(p, pictures['without zoom'][step]); print('%-16s %-10s %d of %d pixels differ' % (name, step, n, SW * SH))
        if n > SW * SH / 2000: bad.append('%s, %s: not as without zoom' % (name, step))
sys.exit('FAIL  ' + '; '.join(bad)) if bad else print('ok')
