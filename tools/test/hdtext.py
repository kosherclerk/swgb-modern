"""HD text in the game: lines must not fall back to the game's own font or
disappear. Databank while its lists are dragged; technology tree with a
description card (nothing around it changes, no letter drawn twice); scores
while the zoomed camera moves fast.   usage: hdtext.py [program] [folder with the dlls]"""
import math
import sys
from collections import Counter
import gamelib
from gamelib import *

exe = program()

bad = []


def old_font(p):
    """rows of p with white text but no smooth letter edges, in two strips that overlap:
    a single one can have only the straight middle of some letters"""
    out = []
    for y in range(0, p.h - 40, 20):
        white = smooth = 0
        for yy in range(y, y + 40, 3):
            r = p.data[yy * p.w * 4:(yy + 1) * p.w * 4]
            for red, green in zip(r[2::4], r[1::4]):
                if red > 90 and abs(red - green) < 30:
                    if red > 240: white += 1
                    else: smooth += 1
        if white > 150 and smooth < white * .004: out.append(y)
    return [y for y in out if y + 20 in out]


def drag(x, y0, y1, area, seconds, speed):
    """drags a scroll bar up and down; pictures of the area meanwhile"""
    shots = {}; taken = 0
    move(x, y0 + int(4 * k)); time.sleep(.1); gamelib._button(2); t0 = time.time()
    while time.time() - t0 < seconds:
        move(x, (y0 + y1) / 2 - math.cos((time.time() - t0) * speed) * (y1 - y0) / 2); time.sleep(.004)
        p = grab(*area); shots[zlib.crc32(p.data)] = p; taken += 1
    gamelib._button(4); time.sleep(.2)
    print('%d pictures taken in %.1f s' % (taken, time.time() - t0))
    return list(shots.values())


with Session(exe=exe, dlls=sys.argv[1] if len(sys.argv) > 1 else None, Display__Filter='nearest', Enhancements__HDText=1, Enhancements__SmoothFog=1,
             Zoom__Enabled=1, Zoom__MaxOut=100, Zoom__MaxIn=150) as s:
    k = min(SW / 800, SH / 600); ox, oy = (SW - 800 * k) / 2, (SH - 600 * k) / 2
    X, Y = lambda v: int(ox + v * k), lambda v: int(oy + v * k)
    s.menu(90, 249); time.sleep(1.5)
    for name, shots in (('topics', drag(X(219.7), Y(50), Y(360), (X(14), Y(22), int(190 * k), int(340 * k)), 4, 7)),
                        ('article', drag(X(728.9), Y(310), Y(490), (X(260), Y(300), int(450 * k), int(190 * k)), 4, 7))):
        wrong = [p for p in shots[::max(1, len(shots) // 40)] if old_font(p)]
        print('databank, %s: %d different pictures, %d with the old font' % (name, len(shots), len(wrong)))
        if len(shots) < 10: bad.append('databank, %s: it did not scroll' % name)
        if wrong: bad.append('databank, %s: old font' % name); wrong[0].save('hdtext_%s.png' % name)
    key(0x1B); time.sleep(.8)

    s.player(); s.menu(600, 228); time.sleep(1.2); s.menu(293, 517); time.sleep(1.5)
    # Expanding Fronts shows the tree in the size of the game, not of the menus
    ef = 'x2' in exe
    outside = s.game(960, 1068) if ef else (X(400), Y(598)); beside = int(s.game(425, 0)[0]) if ef else X(180)
    cards = [(n, *s.game(x, y)) for n, x, y in (('mounted trooper', 645, 173), ('trooper', 710, 173), ('second row', 645, 310))] if ef else \
            [(n, X(x), Y(y)) for n, x, y in (('mounted trooper', 544, 110), ('heavy', 544, 190), ('advanced', 544, 340))]
    rest = lambda: (move(*outside), time.sleep(.5))
    rest(); plain = grab()
    for name, x, y in cards:
        click(x, y); time.sleep(.6); p = grab()
        yellow = lambda q, xx, yy: q.at(xx, yy) == ((255, 255, 255) if ef else (255, 255, 0))
        inside = [(xx, yy) for yy in range(0, SH, 12) for xx in range(0, SW, 12) if yellow(p, xx, yy)]
        if len(inside) < 500: bad.append('card %s: not there' % name); continue
        m = int(6 * k)                                                  # its border and shadow
        x0, x1 = min(a for a, _ in inside) - m, max(a for a, _ in inside) + m; y0, y1 = min(b for _, b in inside) - m, max(b for _, b in inside) + m
        # text left of the card and under it stays; the tree itself may light up what was clicked
        left = [(xx, yy) for yy in range(int(oy), SH - int(20 * k), 2) for xx in range(0 if ef else int(ox), beside, 2)
                if not (x0 <= xx <= x1 and y0 <= yy <= y1) and p.at(xx, yy) != plain.at(xx, yy)]
        # "Create M" + bold "Mounted": the M must look like every other bold M
        twice = False
        if name == 'mounted trooper' and not ef:
            crop = lambda gx, gy, gw, gh: grab(X(gx), Y(gy), int(gw * k), int(gh * k))
            a, b = crop(243, 157, 11, 14), crop(202, 201, 16, 17)
            rows = [[a.data[(r * a.w + 2) * 4:(r * a.w + a.w - 2) * 4] for r in range(4, a.h - 4)]][0]
            twice = not any(all(b.data[((r + dy) * b.w + dx) * 4:((r + dy) * b.w + dx) * 4 + len(row)] == row for r, row in enumerate(rows))
                            for dy in range(0, b.h - len(rows)) for dx in range(0, b.w - len(rows[0]) // 4))
        print('card %s: %d pixels changed beside it%s' % (name, len(left), ', first letter drawn twice' if twice else ''))
        if len(left) > 40 or twice: bad.append('card %s' % name); p.save('hdtext_card_%s.png' % name.replace(' ', '_'))
        click(*(outside if ef else (X(300), Y(590)))); time.sleep(.3)                                # closes the card
        rest()
    key(0x1B); time.sleep(.8)

    s.menu(119, 566); s.wait_log('screen: Game Screen', 25); time.sleep(2.5)
    mid = (SW // 2, SH // 2 - 200); move(*mid); key(0x73); time.sleep(.6)            # F4: scores
    for i in range(6): wheel(1); time.sleep(.25)
    time.sleep(2.2)
    area = (int(SW * .87), int(SH * .66), SW - int(SW * .87), int(SH * .107))
    def go(keys, seconds, shots):
        for v in keys: key(v, True)
        end = time.time() + seconds
        while time.time() < end: shots.append(grab(*area)); time.sleep(.02)
        for v in keys: key(v, False)
    fixed = []
    for turn in range(6):                                # again if somebody overtook meanwhile: the lines change places
        now = []
        for v in (0x25, 0x26, 0x27): go((v,), .5, []); time.sleep(.3); now.append(memoryview(grab(*area).data).cast('I'))
        same = [i for i, v in enumerate(now[0]) if v == now[1][i] == now[2][i] and v & 0xFFFFFF]     # the same over any ground: letters
        if turn == 0 or len(same) > len(fixed): fixed, still = same, now
        if len(fixed) > 3000: break
    shots = []
    for keys in ((0x26,), (0x28,), (0x27, 0x28), (0x25, 0x26), (0x25,), (0x27,)): go(keys, .9, shots)
    # The players' colours are the most common ones in the letters. Their pixels are counted, because the
    # game changes numbers and order (somebody overtakes) meanwhile; the old font has 1.5 times as many full-coloured ones.
    common = Counter(still[0][i] for i in fixed).most_common(8)
    colours = [c for c, n in common if n >= max(100, common[0][1] / 5)]        # not the shades of their edges
    # Only where the lines are: a building of a player beside them has the same colours.
    rows, columns = [i // area[2] for i in fixed], [i % area[2] for i in fixed]
    left, right = max(0, min(columns, default=0) - 8), max(columns, default=0) + 9
    def letters(m):
        n = Counter()
        for y in range(min(rows, default=0), max(rows, default=0) + 1): n.update(m[y * area[2] + left:y * area[2] + min(right, area[2])])
        return [n[c] for c in colours]
    usual = letters(still[0]); shares = []; most = 0
    for p in shots:
        parts = [a / b for a, b in zip(letters(memoryview(p.data).cast('I')), usual)]
        shares.append(min(parts, default=0))
        # more of a colour with the letters as they were: a unit of that player went by under them
        v = memoryview(p.data).cast('I'); kept = sum(v[i] == still[0][i] for i in fixed) / max(1, len(fixed))
        if max(parts, default=0) > most and kept < .8: most = max(parts); fullest = p
    print('scores: %d letter pixels, %d colours, %d pictures, %.0f %% of them always there' % (len(fixed), len(colours), len(shots), 100 * min(shares)))
    if len(fixed) < 500: bad.append('scores: not found')
    elif most > 1.3: bad.append('scores: old font'); fullest.save('hdtext_scores_old.png')
    elif min(shares) < .8: bad.append('scores: letters missing'); shots[shares.index(min(shares))].save('hdtext_scores.png')
    grab().save('hdtext_end.png')
    if not s.alive(): bad.append('the game ended')
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
