"""How fast network games are: Expanding Fronts, the original game and this mod, measured the same way.
Two hidden copies play each other on this PC (multiplayer.py), so one clock sees both. For each match:
  order    ms from a player's click until their unit moves (the middle value), on their own PC and on the other one
  turn     ms per turn of the engine; the longest ones are the hitches that players see
  speed    game time per second, without the factor of the speed setting: must stay that of the original game
  start    s until the turns are within a quarter of their later length
  sent     packets and bytes per second of one PC, with 28 bytes for each packet, or 40 in a TCP connection
           (Expanding Fronts sends its turns with one; Windows' own confirmations for that are not counted)
  lost     clicks after which no unit moved: mostly because they stood there already (-v clicks again)
usage: netbench.py [game ...] [line ...] [--seconds=20] [--dlls=folder with another build]
  games: ef (without this mod) ef+mod mod fast original fast+original     lines: lan dsl far bad wifi burst     without names: ef and fast on all lines
The results go to test/out/netbench.json and the last ones are shown for comparison."""
import ctypes as C
import json
import statistics
import struct
import threading
import multiplayer as M
from multiplayer import *

# as sent, each way: ms (up to half as long again), lost packets in 100, and for how many ms all after one of these are lost too
LINES = dict(lan=None, dsl='15,0', far='50,1', bad='150,3', wifi='20,1,30', burst='50,2,8')
PLAIN = dict(wrapper=os.path.join(gamelib.ROOT, '..', '_wrappers', 'Game_cnc'), wrapper_ini={'renderer': 'gdi'})
SAME = dict({k: v for k, v in M.FEW.items() if k not in ('Display__Renderer', 'Fixes__GameFPS')}, Fixes__FastTurns=0)
FAST = dict(SAME, Fixes__FastTurns=1)
GAMES = {'ef': (PLAIN, PLAIN), 'ef+mod': (SAME, SAME), 'mod': (SAME, SAME), 'fast': (FAST, FAST), 'original': (PLAIN, PLAIN), 'fast+original': (FAST, PLAIN)}
RESULTS = os.path.join(gamelib.OUT, 'netbench.json')
now = time.perf_counter                                        # the same clock in every process


class Watch(threading.Thread):
    """notes when the turns of both games change and when a unit starts to move"""
    def __init__(self, pids):
        super().__init__(daemon=True)
        open_ = C.windll.kernel32.OpenProcess; open_.restype = C.c_void_p
        self.nets = [netstate.Net(open_(0x410, 0, pid)) for pid in pids]
        self.turns, self.units, self.moved, self.end = [[], []], None, [None, None], False
        self.net = [n.u(n.u(n.at) + 0x1B4) for n in self.nets]

    def objects(self, i, player):
        """the units of a player in the memory of game i: {number: address}"""
        n = self.nets[i]; world = n.u(n.u(n.at) + 0x420); owner = n.u(n.u(world + 0x4C) + 4 * player); there = n.u(owner + 0x78)
        out = {}
        for a in struct.unpack('<%dI' % n.u(there + 8), n.read(n.u(there + 4), 4 * n.u(there + 8))):
            if a: out[n.u(a + 0x10)] = a
        return out

    def place(self, i, at): return self.nets[i].read(at + 0x48, 8)

    def order(self, units):
        """units: for each game the address and place of the same units, which stand still"""
        self.units, self.moved = units, [None, None]

    def run(self):
        last = [None, None]
        while not self.end:
            for i in (0, 1):
                try:
                    t = self.nets[i].u(self.net[i] + 0x10C8)
                    if t != last[i]: self.turns[i].append((now(), t)); last[i] = t
                    if self.units and self.moved[i] is None and any(self.place(i, a) != was for a, was in self.units[i]): self.moved[i] = now()
                except OSError: return
            time.sleep(.0005)

    def lengths(self, since, until=None):
        """ms of each turn; skipped numbers share the time"""
        out = []
        for row in self.turns:
            row = [r for r in row if r[0] >= since and (until is None or r[0] <= until)]
            for (a, m), (b, n) in zip(row, row[1:]): out += [1000 * (b - a) / max(n - m, 1)] * max(n - m, 1)
        return out


def percentile(v, p): v = sorted(v); return v[min(int(len(v) * p / 100), len(v) - 1)] if v else 0


def still(w, units):
    """waits until some of these units have stood still in both games for a while; those, with their places"""
    rows = list(zip(*units)); was, since, end = {}, {}, now() + 8
    while now() < end:
        for row in rows:
            at = [w.place(i, a) for i, a in enumerate(row)]
            if at != was.get(row) or at[0] != at[1]: was[row], since[row] = at, now()
        there = [row for row in rows if now() - since[row] > .4]
        if there and now() > end - 7.5: return [[(row[i], was[row][i]) for row in there] for i in (0, 1)]
        time.sleep(.01)
    return None


def measure(name, line, seconds):
    folder, exe = ('EF', 'battlegrounds_x2.exe') if name.startswith('ef') else ('Game', 'battlegrounds_x1.exe')
    random.seed(7)
    with Match(*GAMES[name], exe=(exe,) * 2, folder=folder, line=LINES[line]) as m:
        m.room(); m.start(0); began = now(); m.turns, m.wrong = {}, []
        w = Watch(m.pids); w.start(); wait = 22 if line != 'bad' else 26
        choose = lambda p: p('(move(%s), _button(2), move(%s), _button(4))' % (spot(700, 250), spot(3100, 1450)))      # the units
        for p in m.both: choose(p)
        time.sleep(wait - 6)
        both = [set.intersection(*(set(w.objects(i, player)) for i in (0, 1))) for player in (1, 2)]
        there = [[[w.objects(i, player)[k] for k in sorted(both[player - 1])] for i in (0, 1)] for player in (1, 2)]
        time.sleep(max(0, began + wait - now()))
        sent = lambda: [p("struct.unpack_from('<4i', Agent.memory, 324)") for p in m.both]
        clock = lambda: (now(), w.nets[0].u(w.nets[0].u(w.nets[0].u(w.nets[0].at) + 0x420) + 0x10))
        first, since, own, other, lost, n, time0 = sent(), now(), [], [], [], 0, clock()
        while now() < since + seconds or len(own) < 12 and now() < since + 2 * seconds:
            who = n % 2; units = there[who]; n += 1; m.look()
            calm = still(w, units)
            if not calm: lost.append('no unit stood still'); continue
            time.sleep(random.random() * .1); w.order(calm)
            x, y = (1130 if n // 2 % 2 else 930) + random.randint(-40, 40), 1230 + random.randint(-60, 60)      # grass below the command center
            clicked = m.both[who]('(move(%s), time.sleep(.06), time.perf_counter(), _button(8), _button(16))[2]' % spot(x, y))
            end = now() + 4
            while now() < end and None in w.moved: time.sleep(.005)
            if None in w.moved or min(w.moved) <= clicked:
                lost.append('nothing moved' if None in w.moved else 'moved before')
                if None in w.moved: choose(m.both[who])        # done too early after the start, that has no effect
                if '-v' in sys.argv:
                    was, w.moved = list(w.moved), [None, None]
                    m.both[who]('(move(%s), time.sleep(.06), _button(8), _button(16))' % spot(x, y)); time.sleep(1.5)
                    print('   lost: click %d of player %d at %d,%d, units at %s, moved %s, again: %s' % (n, who + 1, x, y, [struct.unpack('<2f', c[1]) for c in calm[who]], was, [v is not None for v in w.moved]), flush=True)
                continue
            own.append(1000 * (w.moved[who] - clicked)); other.append(1000 * (w.moved[1 - who] - clicked))
        factor = struct.unpack('<f', w.nets[0].read(w.nets[0].u(w.nets[0].u(w.nets[0].at) + 0x420) + 0x24, 4))[0]
        took, last, time1 = now() - since, sent(), clock()
        if not own: raise RuntimeError('no click counted: %s' % lost)
        m.look()
        turn = w.lengths(since, since + took); usual = statistics.mean(turn)
        early = [(t[0], x) for t, x in zip(w.turns[0][1:], w.lengths(0)[:len(w.turns[0]) - 1])]
        start = next((t - began for k, (t, _) in enumerate(early) if statistics.mean(x for _, x in early[k:k + 6]) < usual * 1.25), None)
        speed = m.a("(lambda c: (n.u(c+0x11C), n.u(c+0x12C), [n.u(c+0x1E8+4*i) for i in range(2)]))(n.u(n.u(n.u(n.at)+0x1B4)+0x15FC))")
        w.end = True; w.join()
        if '-v' in sys.argv:
            for i in (0, 1):
                if GAMES[name][i] is not PLAIN: print('\n'.join('   %d ' % (i + 1) + l for l in m.log(i).splitlines() if re.search('network game: (turns of .*x|waiting|went|lost messages|after|player)', l)), flush=True)
        per = [sum(l[k] - f[k] for f, l in zip(first, last)) / 2 / took for k in range(4)]
        return dict(order=statistics.median(own), clicked=[round(v) for v in own], order95=percentile(own, 95), other=statistics.median(other), clicks=len(own), lost=len(lost), why=sorted(set(lost)), speed=(time1[1] - time0[1]) / 1000 / (time1[0] - time0[0]) / factor, turn=usual, turn95=percentile(turn, 95),
                    longest=max(turn), start=start, packets=per[0] + per[2], bytes=per[1] + 28 * per[0] + per[3] + 40 * per[2], length=speed[0] * speed[1], buf=speed[0], gran=speed[1], wait=speed[2],
                    compared=len(m.turns), wrong=m.wrong[:3])


def show(name, line, r, last=None):
    print('%-14s %-4s order %4.0f ms (95%%: %4.0f), other PC %4.0f | turn %4.0f ms (95%%: %4.0f, longest %4.0f), %d x %d | speed %.2f | start %4.1f s | sent %3.0f/s %5.0f B/s | %d clicks, %d lost%s' % (
        name, line, r['order'], r['order95'], r['other'], r['turn'], r['turn95'], r['longest'], r['buf'], r['gran'], r['speed'], r['start'] or 99, r['packets'], r['bytes'], r['clicks'], r['lost'],
        ' | OUT OF SYNC ' + str(r['wrong']) if r['wrong'] else ''), (r['clicked'], r['why']) if '-v' in sys.argv else '', flush=True)
    if last: print('%19s last run %3.0f ms (95%%: %4.0f)                | turn %4.0f ms (95%%: %4.0f, longest %4.0f) | speed %.2f' % ('', last['order'], last['order95'], last['turn'], last['turn95'], last['longest'], last['speed']), flush=True)


if __name__ == '__main__':
    names = [a for a in sys.argv[1:] if a in GAMES] or ['ef', 'fast']
    lines = [a for a in sys.argv[1:] if a in LINES] or list(LINES)
    seconds = next((float(a[10:]) for a in sys.argv if a.startswith('--seconds=')), 20)
    gamelib.Agent.build(); os.makedirs(M.HOME, exist_ok=True)
    kept = json.load(open(RESULTS)) if os.path.exists(RESULTS) else {}
    ef = any(n.startswith('ef') for n in names)
    if ef: gamelib.EfRegistry.set({}); os.environ['SWGB_EF_HELD'] = '1'
    try:
        with M.Door():                                         # no other match beside it, it would change the times
            for i in (1, 2): gamelib.copies(os.path.join(M.HOME, str(i)), ef)
            with Lan():
                for line in lines:
                    for name in names:
                        try: r = measure(name, line, seconds)
                        except RuntimeError as e: print(name, line, 'FAILED', e, flush=True); continue
                        last, kept[name + ' ' + line] = kept.get(name + ' ' + line), r; show(name, line, r, last)
                        with open(RESULTS, 'w') as f: json.dump(kept, f, indent=1)
    finally:
        if ef: del os.environ['SWGB_EF_HELD']; gamelib.EfRegistry.restore()
