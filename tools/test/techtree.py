"""Technology tree: while it scrolls, every picture must be a part of the tree
as it looks at rest - no torn pieces, no texts left behind or missing.
Without zoom only: scaled by a fraction, no picture is another one shifted.
With both arrow keys down, it must go the way of the one pressed last.
The numbers of the levels must not cover the text below them.
On a high screen (1440) only: the tree must reach the bottom.
usage: techtree.py [program] <hdtext 0|1> [height] [folder with the dlls]"""
import sys
from gamelib import *

exe = program()
hd = int(sys.argv[1])
H = int(sys.argv[2]) if len(sys.argv) > 2 else 1080
W = H * 16 // 9
bad = []
with Session(exe=exe, dlls=sys.argv[3] if len(sys.argv) > 3 else None, Display__GameWidth=W, Display__GameHeight=H, Enhancements__HDText=hd, Zoom__Enabled=0) as s:
    s.campaign()
    key(0x71); time.sleep(1.2)                                  # F2
    first = grab(); first.save('tree_%d_%d.png' % (hd, H))
    k = min(SW / W, SH / H); ox, oy = (SW - W * k) / 2, (SH - H * k) / 2
    y0, h = int(oy + 20 * k), int(300 * k)                      # rows with boxes and names, right of the text panel
    x0, w = int(ox + 700 * k), int((W - 760) * k)
    # the rows' own art, down to the last lines: scan lines in every part of the height
    empty = [y for y in range(0, H - 40, 40)
             if not any(sum(first.at(int(ox + x * k), int(oy + (y + i) * k))) > 60 for i in range(40) for x in range(1000, 1100, 7))]
    if empty: bad.append('empty at the heights %s of %d' % (empty, H))
    # the number of a level, "1st" and "Tech Level" below each other: three white parts with room between
    for level in range(4):
        white = [any(min(first.at(int(ox + x * k), int(oy + (y + .5) * k))) > 250 for x in range(490, 575, 2)) for y in range(level * H // 4 + 30, level * H // 4 + H // 4 - 40)]
        parts = sum(a and not b for a, b in zip(white, white[1:]))
        if parts < 3: bad.append('level %d: the number covers the text below it' % (level + 1))
    move(SW * .1, SH * .5)                                      # beside the tree: boxes under the pointer light up

    def scroll(vk, seconds):
        key(vk, True); out = []; end = time.time() + seconds
        while time.time() < end: out.append(grab(x0, y0, w, h))
        key(vk, False); time.sleep(.3)
        return out

    def rows(p, step=9):
        return [p.data[y * p.w * 4:(y + 1) * p.w * 4] for y in range(0, p.h, step)]

    def offset(a, b):
        """b is a moved left by how many pixels? (None: not a shifted copy)"""
        n = 400 * 4
        blocks = [(start, [r[start * 4:start * 4 + n] for r in rows(a)]) for start in range(100, a.w - 400, 100)]
        for start, pa in sorted(blocks, key=lambda i: -len(set(i[1])))[:4]:     # those with the most to recognise
            if len(set(pa)) < 6: break
            for pos in range(0, start + 1):
                if all(rb[pos * 4:pos * 4 + n] == ra for rb, ra in zip(rows(b), pa)): return start - pos
        return None

    def differ(a, b, d):
        """pixels in which b is not a moved left by d: count and box"""
        n, seen = (a.w - d) * 4, []
        for y in range(a.h):
            ra, rb = a.data[y * a.w * 4 + d * 4:y * a.w * 4 + d * 4 + n], b.data[y * b.w * 4:y * b.w * 4 + n]
            if ra != rb: seen += [(x // 4, y) for x in range(0, n, 4) if ra[x:x + 3] != rb[x:x + 3]]
        return seen and (len(seen), min(x for x, _ in seen), min(y for _, y in seen), max(x for x, _ in seen), max(y for _, y in seen))

    for x, name in ((0x27, 'right'), (0x25, 'left')) if H == 1080 else ():
        moving = scroll(x, .7)
        print('%s: %d pictures' % (name, len(moving)))
        prev = moving[0]; steps = []
        for i, p in enumerate(moving[1:]):
            d = offset(prev, p) if name == 'right' else offset(p, prev)
            steps.append(d)
            wrong = 'all' if d is None else differ(prev, p, d) if name == 'right' else differ(p, prev, d)
            if wrong:
                bad.append('%s, picture %d is not the previous one shifted (pixels, box: %s; width %d)' % (name, i + 1, wrong, p.w))
                prev.save('tree_bad_%s%d_a.png' % (name, i)); p.save('tree_bad_%s%d_b.png' % (name, i))
            prev = p
        print('  steps', steps)
        if not any(steps): bad.append(name + ': it did not scroll')
    if H == 1080:
        def way():
            time.sleep(.1); out = set(); a = grab(x0, y0, w, h)
            for _ in range(6):                                  # the tree moves every 30 to 60 ms
                time.sleep(.035); b = grab(x0, y0, w, h)
                out.add('right' if offset(a, b) else 'left' if offset(b, a) else 'stands'); a = b
            return out - {'stands'} or {'stands'}
        keys = {'right': 0x27, 'left': 0x25}
        scroll(keys['right'], .5)                               # away from the end
        for old, new in (('left', 'right'), ('right', 'left')):
            key(keys[old], True); alone = way()
            key(keys[new], True); both = way()
            key(keys[new], False); again = way()
            key(keys[old], False); time.sleep(.3)
            print('%s, then %s too: %s, %s, and %s again: %s' % (old, new, alone, both, old, again))
            if (alone, both, again) != ({old}, {new}, {old}): bad.append('%s was held when %s was pressed: it went %s' % (old, new, both))
    if not s.alive(): bad.append('the game ended')
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
