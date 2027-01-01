"""The engine's own view of a network game, read from the memory of the game.
Every 40 turns each player sends sums over its world to the others. The engine keeps the last 55
of them (0x449500 in Clone Campaigns), compares them and ends the game when they differ."""
import ctypes as C
import struct
import time

kernel = C.windll.kernel32
SUMS = ('world', 'players 1', 'players 2', 'players 3', 'settings', 'extra')


class Net:
    def __init__(self, handle, base_game=False):
        self.base_game = base_game
        self.h, self.at = handle, 0x6A0FD4 if base_game else 0x6A3684      # -> the game

    def read(self, at, n):
        b = C.create_string_buffer(n); got = C.c_size_t()
        if not kernel.ReadProcessMemory(C.c_void_p(self.h), C.c_void_p(at), b, C.c_size_t(n), C.byref(got)): raise OSError('no memory at %x' % at)
        return b.raw

    def write(self, at, data):
        """only to plant a fault"""
        kernel.WriteProcessMemory(C.c_void_p(self.h), C.c_void_p(at), data, C.c_size_t(len(data)), None)

    def u(self, at): return struct.unpack('<I', self.read(at, 4))[0]

    def paused(self):
        """also in a single-player game: the engine's own flag, so no guess from the picture"""
        world = self.u(self.u(self.at) + 0x420)
        return bool(world and self.read(world + 0x28, 1)[0])

    def text(self, at): return self.read(at, 40).split(b'\0')[0].decode('latin1')

    def screen(self):
        """the screen shown, and the dialog over it: 'Game Screen / Vote System Dialog'. Unlike Session.screen it needs no log of the mod"""
        try:
            panels = self.u((0x42A05D if self.base_game else 0x42A90D) + 1)
            names = [self.text(self.u(p + 0x1C)) for p in (self.u(panels + 0x10), self.u(panels + 0x1C)) if p]
        except OSError: return ''                              # it changes right now
        return ' / '.join(names)

    def wait(self, name, seconds):
        end = time.time() + seconds
        while time.time() < end:
            if self.screen() == name: time.sleep(.2); return True
            time.sleep(.05)
        return False

    def longest(self, seconds):
        """ms of the longest turns in that time, the longest one first"""
        net = self.u(self.u(self.at) + 0x1B4); end = time.time() + seconds; at = []; last = None
        while time.time() < end:
            turn = self.u(net + 0x10C8)
            if turn != last: at.append(time.perf_counter()); last = turn
            time.sleep(.001)
        return sorted((round(1000 * (b - a)) for a, b in zip(at[1:], at[2:])), reverse=True)[:5]

    def often(self):
        """sums every 5 turns instead of every 40"""
        sums = self.u(self.u(self.u(self.at) + 0x1B4) + 0x1600); self.write(sums + 0x34, struct.pack('<I', 5))

    def plant(self):
        """gives the second player 100 more of the first resource, on this PC only"""
        world = self.u(self.u(self.at) + 0x420); player = self.u(self.u(world + 0x4C) + 8)
        for at in range(player, player + 0x300, 4):
            values = self.u(at)                                # the resources: floats, 200 200 100 250 at the start or a little less
            try: r = struct.unpack('<4f', self.read(values, 16))
            except OSError: continue
            if 0 < r[0] <= 400 and all(0 < x <= 2000 and x == int(x) for x in r): self.write(values, struct.pack('<f', r[0] + 100)); return hex(at - player)
        raise RuntimeError('no resources found')

    def nudge(self):
        """moves a unit of the second player by a quarter of a tile, on this PC only: too little for the engine's sums"""
        world = self.u(self.u(self.at) + 0x420); units = self.u(self.u(self.u(world + 0x4C) + 8) + 0x78)
        spots = [self.u(self.u(units + 4) + 4 * i) + 0x48 for i in range(self.u(units + 8))]
        x = {at: struct.unpack('<f', self.read(at, 4))[0] for at in spots}
        # best a building: it stands on a corner or in the middle of a tile, and stays there
        at = min((at for at in spots if x[at] % 1 < .7), key=lambda at: x[at] % .5 != 0)
        self.write(at, struct.pack('<f', x[at] + .25))
        return self.u(world + 0x10)

    def reroll(self):
        """gives the next step another random number to begin with, on this PC only"""
        world = self.u(self.u(self.at) + 0x420); self.write(world + 0x90, struct.pack('<I', self.u(world + 0x90) ^ 1))
        return self.u(world + 0x10)

    def state(self):
        """None outside a battle; sums: {(player, turn): (time, sums...)}"""
        game = self.u(self.at); world = self.u(game + 0x420) if game else 0
        if not world: return None
        net = self.u(game + 0x1B4); sync = self.u(net + 0x1600)
        if self.u(sync) != net: return None
        sums = {}
        for r in struct.iter_unpack('<9I', self.read(sync + 0x38, 55 * 36)):
            if r[0]: sums[r[0], r[2]] = (r[1],) + r[3:]
        return dict(time=self.u(world + 0x10), turn=self.u(net + 0x10C8), me=self.u(net + 0x10E0), checking=self.u(sync + 0x24),
                    good=self.u(sync + 0x1C), bad_turn=self.u(sync + 0x30), status=struct.unpack('<8I', self.read(net + 0x1FBC, 32)),
                    paused=self.u(world + 0x28), sums=sums)


def compare(states):
    """the turns that several games have sums of, and what differs: ([turns], ['turn 80: players 1 ...'])"""
    own = [{t: v for (p, t), v in s['sums'].items() if p == s['me']} for s in states]
    both = sorted(set.intersection(*(set(o) for o in own)))
    bad = []
    for t in both:
        rows = [o[t] for o in own]
        for i, name in enumerate(('time',) + SUMS):
            if len({r[i] for r in rows}) > 1: bad.append('turn %d: %s %s' % (t, name, ' '.join('%x' % r[i] for r in rows)))
    return both, bad
