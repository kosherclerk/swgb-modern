"""Where did the worlds of two players part? Compares the logs of two PCs after "OUT OF SYNC", see
src/ddraw/netlog.cpp: the first step with different positions, orders that were not the same or not carried
out at the same time, the first step in which they did not draw the same random numbers, and the units that
are not in the same place. Every step begins with the number the one before it left, so the fault is in the
step before the first one with another number. Callers that only one PC has are normal (sounds, the computer
player): the engine puts the number back after them.
usage: netlogs.py <SWGBModern.log of one player> <that of the other>"""
import re, struct, sys


def read(text):
    """the last game in a log that got out of sync: {time: sum}, {(number, turn): (time, size, sum, shorter sum)}, {(player, number, type): (x, y)}"""
    # only the first notice of a game comes with the details
    part = ([''] + [x for x in text.split('OUT OF SYNC') if '  exact positions' in x])[-1]
    take = lambda what: ' '.join(re.findall(r'  %s[^:]*:[^ ]* (.*)' % what, part)).split()
    steps = {int(t): s for t, s in (x.split(':') for x in take('exact positions'))}
    orders = {tuple(map(int, k.split('/'))): (int(t), *rest.split(',')) for k, t, rest in (re.split('[@:]', x) for x in take('orders'))}
    units = {tuple(map(int, k.split('/'))): tuple(struct.unpack('>f', bytes.fromhex(v))[0] for v in xy.split(',')) for k, xy in (x.split(':') for x in take('units'))}
    return steps, orders, units


def draws(text):
    """{time: (the random number at the start of the step, [who drew one in it])}"""
    part = ([''] + [x for x in text.split('OUT OF SYNC') if '  exact positions' in x])[-1]
    words = ' '.join(re.findall(r'  random numbers[^:]*:[^ ]* (.*)', part)).split()
    return {int(t): (r.split(',')[0], r.split(',')[1:]) for t, r in (x.split(':') for x in words)}


def parted(a, b):
    """the last step that began with the same random number and what both did in it, and the first that did not"""
    a, b = draws(a), draws(b); both = sorted(a.keys() & b.keys())[1:]        # the first one can be cut off
    first = next((i for i, t in enumerate(both) if a[t][0] != b[t][0]), None)
    if first is None: return None
    return {'first step': both[first], **({'step before': both[first - 1], 'one player': a[both[first - 1]][1], 'the other': b[both[first - 1]][1]} if first else {})}


def equal(a, b):
    """was it the same order at the same time? On the PC that received it, it can have 12 bytes more, see netlog.cpp"""
    if not a or not b or a[0] != b[0]: return False
    a, b = sorted((a, b), key=lambda x: int(x[1]))
    return a[1:3] == b[1:3] or int(b[1]) == int(a[1]) + 12 and b[3] == a[2]


def compare(a, b):
    (s, o, u), (t, p, v) = read(a), read(b); both = sorted(s.keys() & t.keys())
    odd = [x for x in both if s[x] != t[x]]; same = max((x for x in both if s[x] == t[x]), default=-1)
    # Worlds that parted stay different. A step alone was looked at too early by one of the PCs.
    first = next((x for x in odd if x > same), None); alone = [x for x in odd if x < same]
    since = max(min(s, default=0), min(t, default=0))        # orders that both still remember,
    until = min(max(s, default=0), max(t, default=0))        # and that both have come to: they notice the fault at different times
    return {'steps compared': len(both), 'first different step': first, 'last same step': same if same >= 0 else None, 'different before that, then the same again': alone,
            'orders that differ': {k: (o.get(k), p.get(k)) for k in sorted(o.keys() | p.keys(), key=lambda k: k[1]) if not equal(o.get(k), p.get(k)) and all(since < q[k][0] < until for q in (o, p) if k in q)},
            'random numbers differ': parted(a, b),
            'units that differ': {k: (u.get(k), v.get(k)) for k in sorted(u.keys() | v.keys()) if u.get(k) != v.get(k)}}


if __name__ == '__main__':
    if len(sys.argv) != 3: sys.exit(__doc__)
    for k, v in compare(*(open(f, encoding='utf-8', errors='replace').read() for f in sys.argv[1:])).items():
        print('%s: %s' % (k, v if not isinstance(v, dict) else len(v)))
        for x in list(v.items())[:40] if isinstance(v, dict) else (): print('   ', *x)
