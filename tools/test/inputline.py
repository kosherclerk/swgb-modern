"""A line to type in, drawn into the picture (inputline.cpp). Under Wine on Wayland the control itself
is covered; here it is cut away, so only the mod's picture of it can be seen. The name must appear
letter by letter and look like the real control, with a caret and without coloured edges. The second game has zoom and HD text on:
Save Game must be shown whole, not cut like the battlefield. The third is as large as the screen, so
nothing is enlarged and the control has the size that the game gave it.
usage: inputline.py [program] [folder with another build's DLLs]"""
import sys
from gamelib import *

exe = program(); bad = []
os.environ['SWGB_BACKGROUND'] == '1' or sys.exit('only as a hidden game')


def control(): return C.c_void_p(struct.unpack_from('<I', Agent.memory, 320)[0])


def place(h):
    r = (C.c_long * 4)(); user.GetWindowRect(h, r); o = (C.c_long * 4)(); user.GetWindowRect(C.c_void_p(Agent.main()), o)
    return r[0] - o[0], r[1] - o[1], r[2] - r[0], r[3] - r[1]


def light(p): return sum(1 for v in memoryview(p.data).cast('I') if max(v & 255, v >> 8 & 255, v >> 16 & 255) > 120)


def coloured(p):
    """pixels of another hue than the letters, which are white: ClearType's edges are orange and blue"""
    return sum(1 for v in memoryview(p.data).cast('I') if max(v & 255, v >> 8 & 255, v >> 16 & 255) > 90 and max(v & 255, v >> 8 & 255, v >> 16 & 255) - min(v & 255, v >> 8 & 255, v >> 16 & 255) > 60)


def check(name):
    if not typing(): grab().save('inputline_none.png'); bad.append(name + ': no line to type in'); return
    time.sleep(.3); box = place(control()); empty = light(grab(*box))
    text('KEEP'); time.sleep(.2); real = grab(*box)
    cut = user.SetWindowRgn(control(), C.c_void_p(gdi.CreateRectRgn(0, 0, 0, 0)), 1); time.sleep(.3)
    blinks = []
    for _ in range(12): blinks.append(grab(*box)); time.sleep(.1)
    text('MESAFE'); time.sleep(.3); ten = light(grab(*box)); grab().save('inputline_%s.png' % name)
    for n, p in (('real', real), ('mine', blinks[0])): p.save('inputline_%s_%s.png' % (name, n))
    def unlike(p): return sum(1 for a, b in zip(memoryview(real.data).cast('I'), memoryview(p.data).cast('I')) if any(abs((a >> k & 255) - (b >> k & 255)) > 24 for k in (0, 8, 16)))
    four, off = [light(p) for p in blinks], min(map(unlike, blinks))
    print('%s: line %s, cut away %d; light pixels: empty %d, 4 letters %d to %d, 10 letters %d; %d of %d pixels unlike the control' % (name, box, cut, empty, min(four), max(four), ten, off, box[2] * box[3]))
    print('  coloured pixels: control %d, mine %d' % (coloured(real), coloured(blinks[0])))
    if coloured(real) + coloured(blinks[0]): bad.append(name + ': the letters have coloured edges')
    if not cut: bad.append(name + ': the control could not be cut away')
    if min(four) < empty + 100 or ten < empty + (min(four) - empty) * 1.6: bad.append(name + ': the letters are not seen')
    if off > 60: bad.append(name + ': unlike the control')
    if max(four) == min(four): bad.append(name + ': no caret')


for hd in (int(os.environ['HD']),) if 'HD' in os.environ else (0, 1, 2):
    size = dict(Display__GameWidth=SW, Display__GameHeight=SH) if hd == 2 else {}
    with Session(exe=exe, dlls=sys.argv[1] if len(sys.argv) > 1 else None, Debug__InputLine=1, Enhancements__HDText=hd % 2, Zoom__Enabled=hd % 2, **size) as s:
        s.campaign(); time.sleep(1)
        key(0x0D); check('chat_%d' % hd); key(0x1B); time.sleep(.5)
        grab().save('inputline_closed_%d.png' % hd)
        if size: continue
        key(0x79); s.screen('Game Screen / Menu Dialog')
        click(1936 * SW / 3840, (882 if 'x2' in exe else 916) * SH / 2160); s.screen('Save Game Screen'); time.sleep(.3)
        check('save_%d' % hd)
        click(.788 * SW, .928 * SH)                      # Cancel, seen and pressed in the same place
        if not s.screen('Game Screen'): bad.append('save_%d: Cancel is not where it should be' % hd); grab().save('inputline_cancel.png')
        if not s.alive(): bad.append('the game closed')
sys.exit('FAIL  ' + '; '.join(bad)) if bad else print('ok')
