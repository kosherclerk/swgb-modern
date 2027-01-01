"""Network games on this PC: two hidden copies of the game play each other through DirectPlay.
Their connections stay on this computer (agent.cpp). Both players give orders, and the sums that
the engine makes of its world are compared: every PC has to compute exactly the same game.
usage: multiplayer.py [scenario ...] [--dlls=folder with an older build]      without a name: all but ef
Under Wine without the scenario with the launcher's part."""
import ctypes as C
import glob
import json
import msvcrt
import os
import re
import random
import socket
import struct
import subprocess
import sys
import time
import winreg
os.environ['SWGB_BACKGROUND'] = '1'
import gamelib
import netlogs
import netstate
from peer import Peer

ALL = dict(Enhancements__HDText=1, Enhancements__SmoothFog=1, Zoom__Enabled=1, Fixes__GameFPS=120, Fixes__AutoSaveMinutes='0.1')
FEW = {'Fixes__GameFPS': 0, 'Display__Renderer': 'software', 'Display__GameWidth': 1024, 'Display__GameHeight': 768, 'Fixes__FastNetworkCheck': 0, 'Fixes__LargeBattles': 0,
       'Fixes__PauseOnFocusLoss': 0, 'Display__LockCursor': 0}
TOP = os.path.join(gamelib.ROOT, 'build', 'net') if gamelib.WINE else os.path.join(gamelib.ROOT, '..', '_test_net')
HOME = os.path.join(TOP, os.environ.get('SWGB_NET', ''))                 # run.py plays several matches at once, each in a folder of its own
DLLS = next((os.path.abspath(a[7:]) for a in sys.argv if a.startswith('--dlls=')), None)
bad = []


def check(what, ok, more=''):
    print(('  ok    ' if ok else '  WRONG ') + what + ('' if ok else ': %s' % (more,)), flush=True)
    if not ok: bad.append(what)


def spot(x, y):
    """a place on a 3840x2160 screen, as arguments for the game's own process"""
    return '%d * SW // 3840, %d * SH // 2160' % (x, y)


class Door:
    """DirectPlay finds a game through one port of the PC. So one match at a time may look for its
    players: from the main menu until the battle has begun. After that nobody can join it any more,
    and the next one may start. Whoever has the door can take it again: `with Door()` keeps others out."""
    file, times = None, 0

    def __enter__(self):
        if not Door.times:
            os.makedirs(TOP, exist_ok=True); f = open(os.path.join(TOP, 'lock'), 'w')
            while True:
                try: msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1); break
                except OSError: time.sleep(.3)
            Door.file = f
        Door.times += 1
        return self

    def __exit__(self, *exc):
        Door.times -= 1
        if not Door.times: Door.file.close(); Door.file = None


class Lan:
    """The connection that each game proposes in its menu: the local network. The setting is
    the player's, so it is put back afterwards, or by the next run if this one gets killed."""
    KEY = r'Software\LucasArts Entertainment Company LLC\Star Wars Galactic Battlegrounds%s\1.0'
    GAMES = '', ': Clone Campaigns', ': Expanding Fronts'
    NAMES = 'Default SWGB Multiplayer Service', 'MP Game Speed'
    TCP = 'Local (LAN) TCP/IP Connection'
    KEPT = os.path.join(gamelib.OUT, 'net_settings.json')

    @classmethod
    def write(cls, game, name, old):
        with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER, cls.KEY % game, 0, winreg.KEY_ALL_ACCESS) as k:
            if old: winreg.SetValueEx(k, name, 0, old[1], old[0])
            else:
                try: winreg.DeleteValue(k, name)
                except FileNotFoundError: pass

    @classmethod
    def read(cls, game, name):
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, cls.KEY % game) as k: return winreg.QueryValueEx(k, name)
        except FileNotFoundError: return None

    def __enter__(self):
        if os.environ.get('SWGB_NET'): return               # run.py does it for all matches
        self.restore()
        with open(self.KEPT, 'w') as f: json.dump([(g, n, self.read(g, n)) for g in self.GAMES for n in self.NAMES], f)
        for g in self.GAMES: self.write(g, self.NAMES[0], (self.TCP, winreg.REG_SZ))

    def __exit__(self, *exc):
        if not os.environ.get('SWGB_NET'): self.restore()

    def restore(self):
        if not os.path.exists(self.KEPT): return
        with open(self.KEPT) as f: old = json.load(f)
        for g, n, v in old: self.write(g, n, v)
        os.remove(self.KEPT)


class Gungans(Exception):
    """A player without the mod got the Gungans. On some maps that game is out of sync from the start, also when nobody
    has the mod (src/ddraw/mapground.cpp), so it says nothing: another match is played"""


class Helper:
    """Not the games answer when somebody looks for a room, but one helper of Windows for all games of the PC
    (dplaysvr.exe, port 47624). It counts the programs that have opened a room, and ends itself when the last of them
    has ended. It takes no lock for that (0x4017CD): a game that opens a room at this moment still gets the answer that
    all is well, but nobody ever finds the room (forced on purpose, and seen once in 32 matches side by side). So the
    test run signs itself up as one more program, and the helper stays until the end of the run."""
    kernel = C.WinDLL('kernel32', use_last_error=True)
    for f in 'OpenMutexW', 'OpenEventW', 'OpenFileMappingW', 'MapViewOfFile': getattr(kernel, f).restype = C.c_void_p
    PID = int(os.environ.get('SWGB_RUN') or os.getpid())                 # of run.py, for all its matches

    @classmethod
    def open(cls, kind, name, access=0x1F0003): return C.c_void_p(getattr(cls.kernel, 'Open%sW' % kind)(access, False, r'Local\__DPHelp%s__' % name))

    @classmethod
    def runs(cls):
        mutex = cls.open('Mutex', 'Mutex', 0x100000)
        return bool(mutex.value and cls.kernel.CloseHandle(mutex))

    @classmethod
    def keep(cls):
        """the message that a game sends when it opens a room (0x5DF06D09 in dpwsockx.dll), with a port that nobody listens on"""
        k, handles = cls.kernel, [cls.open('Mutex', 'Mutex', 0x100000), cls.open('Event', 'Event'), cls.open('Event', 'AckEvent'), cls.open('FileMapping', 'Shared', 0xF001F)]
        mutex, event, answer, shared = handles
        if not (mutex.value and event.value and answer.value and shared.value): raise RuntimeError("the room is open, but Windows' helper for finding rooms does not run")
        view = C.c_void_p(k.MapViewOfFile(shared, 0xF001F, 0, 0, C.c_size_t(0)))
        if k.WaitForSingleObject(mutex, 5000) not in (0, 0x80): raise RuntimeError("Windows' helper for finding rooms is busy")
        try:
            C.memmove(view, struct.pack('<IIII', 2, cls.PID, 0, 0), 16); k.SetEvent(event)
            if k.WaitForSingleObject(answer, 5000): raise RuntimeError("Windows' helper for finding rooms does not answer")
            result = struct.unpack('<I', C.string_at(view, 16)[12:])[0]
        finally: k.ReleaseMutex(mutex); k.UnmapViewOfFile(view); [k.CloseHandle(h) for h in handles]
        if result: raise RuntimeError("Windows' helper for finding rooms: error %#x" % result)


class Match:
    """a creates the game, b joins, and then the players in more (the settings of each)"""
    def __init__(self, a={}, b={}, exe=('battlegrounds_x1.exe',) * 2, folder='Game', line=None, more=()):
        env = {'SWGBM_LINE': line} if line else {}
        # with a saved network game there is one more button in the menu
        for f in glob.glob(os.path.join(HOME, '[1-8]', folder, 'SaveGame', 'Multi', '*.ms?')): os.remove(f)
        self.both = tuple(Peer(os.path.join(HOME, str(i + 1), folder), i, exe=exe[min(i, 1)], env=env, **{'dlls': DLLS, **s}) for i, s in enumerate((a, b, *more)))
        self.a, self.b = self.both[:2]; self.door = None

    def __enter__(self):
        try:
            self.pids = [p.answer() for p in self.both]
        except BaseException: self.__exit__(); raise
        return self

    def __exit__(self, *exc):
        if bad or exc and exc[0] and exc[0] is not Gungans: self.keep()
        for p in self.both: p.__exit__()
        self.found()

    def keep(self):
        """after a failure: a picture and the log of each player, in build/crashes. The next match makes the folders anew"""
        to = os.path.join(gamelib.ROOT, 'build', 'crashes', time.strftime('%m-%d %H.%M.%S match')); os.makedirs(to, exist_ok=True)
        for i, p in enumerate(self.both):
            for what in ('grab().save(%r)' % os.path.join(to, 'player %d.png' % (i + 1)), "None if s.wrapper else open(%r, 'w').write(s.log())" % os.path.join(to, 'player %d.log' % (i + 1))):
                try: p(what)
                except (RuntimeError, OSError): pass             # this one crashed: see Session.keep_crash
        print('  pictures and logs: ' + to, flush=True)

    def look_for(self):
        """nobody else may until found()"""
        if not self.door: self.door = Door().__enter__()

    def found(self):
        if self.door: self.door.__exit__(); self.door = None

    def room(self):
        """from the main menu into the same room"""
        self.look_for(); self.menu(); self.create(); self.join()

    def menu(self):
        """to the list of network games; a new player has to give a name first"""
        for p in self.both:
            p("n.wait('Main Menu', 10)"); p('s.menu(292, 413)')
            if p("n.wait('Main Menu / PlayerName Dialog', 1)"): p("(s.menu(422, 299), text('TEST'), s.menu(324, 353), n.wait('Main Menu', 3), s.menu(292, 413))")
        time.sleep(1.5)

    def create(self):
        for _ in range(4):                                     # a click right after the menu appeared can be lost
            self.a('(s.menu(292, 413), time.sleep(1), s.menu(516, 453))')
            if self.a("n.wait('MP Setup Screen', 6)"): return
        raise RuntimeError('no game was created: ' + self.a('n.screen()'))

    def restore(self):
        """the same with the saved network game, which both must have"""
        a = self.a; self.look_for()
        for p in self.both: p("n.wait('Main Menu', 10)"); p('s.menu(292, 413)')
        time.sleep(1.5); a('s.menu(682, 451)')
        if not a("n.wait('Load Multiplayer Saved Game Screen', 5)"): raise RuntimeError('no saved network game: ' + a('n.screen()'))
        time.sleep(.5); a('s.menu(300, 97)'); time.sleep(.4); a('s.menu(178, 569)')
        if not a("n.wait('MP Setup Screen', 20)"): raise RuntimeError('it was not restored: ' + a('n.screen()'))
        self.join()

    def running(self):
        """a player who waits for a game that has ended would only be "did not join" """
        for i, p in enumerate(self.both):
            code = p('s.p.poll()')
            if code is not None: raise RuntimeError('the game of player %d ended while others joined, code %#x%s' % (i + 1, code, '' if code else ' (Expanding Fronts ends like this after a crash: %TEMP%, battlegrounds_x2.exe_1.*)'))

    def join(self):
        if not gamelib.WINE: Helper.keep()
        out = list(self.both[1:])
        for _ in range(15):                                        # its list of games is filled every few seconds
            for b in out:                                      # the first click can be lost here too: then it is still in the main menu
                if b('n.screen()') == 'Main Menu / OKDialog':  # "Unable to join game." DirectPlay gives up after five seconds, which happens on a busy PC
                    print('  a player could not join and tries again:', re.findall('DirectPlay error.*', b('s.log()'))[-1:], flush=True); b('(s.menu(400, 330), time.sleep(1))')
                if b('n.screen()') == 'Main Menu': b('(s.menu(292, 413), time.sleep(1))')
                b.send("(s.menu(560, 236), s.menu(603, 403), n.wait('MP Setup Screen', 2))[2]"); time.sleep(.3)
            out = [b for b, there in [(b, b.answer()) for b in out] if not there]
            if not out: break
            self.running()
        else:
            i = self.both.index(out[0]); out[0]("grab().save('not_joined.png')")
            raise RuntimeError('player %d did not join, picture not_joined.png: %s\n%s' % (i + 1, out[0]('n.screen()'), '' if out[0]('s.wrapper') else self.log(i)[-1500:]))
        time.sleep(1.5)

    def large(self):
        """a map for 8 players, 200 units for each"""
        for menu, choice in ((153, 263), (240, 412)): self.a('s.menu(772, %d)' % menu); time.sleep(.5); self.a('s.menu(653, %d)' % choice); time.sleep(.5)

    def start(self, computers=1, number=None):
        """number (Battlegrounds.exe only): the start number of the map and of the random civilizations"""
        a = self.a
        for c in range(len(self.both) - 2, len(self.both) - 2 + computers):      # open -> computer
            a('s.menu(41, %d)' % (143 + 24 * c)); time.sleep(.5); a('s.menu(70, %d)' % (168 + 24 * c)); time.sleep(.4)
        a('s.menu(772, 269)'); time.sleep(.5); a('s.menu(620, 337)'); time.sleep(.4)      # speed: fast
        self.begin(number)

    def begin(self, number=None):
        a = self.a
        for p in self.both[::-1]: p('s.menu(88, 517)')                  # ready
        time.sleep(1.5)
        if number is not None:                                 # mov esi,number for "take it from the game, or a random one"; the state of rand()
            for p in self.both: p('(n.write(0x5C63E7, bytes([0xBE, %d, 0, 0, 0, 0xEB, 8, 0x90])), n.write(0x69C5E8, bytes([%d, 0, 0, 0])))' % (number, number))
        for _ in range(5):                                     # on a bad line it can take a while until everybody is known to be ready: "OK", and again
            a('s.menu(118, 568)')
            if not a("n.wait('MP Setup Screen / OKDialog', 1)"): break
            a('s.menu(400, 330)'); time.sleep(1.5)
        for p in self.both:
            if not p("n.wait('Game Screen', 40)"):
                for i, q in enumerate(self.both): q("grab().save('no_battle_%d.png')" % (i + 1))
                raise RuntimeError('the battle did not start: ' + p('n.screen()'))
        self.found()
        for i, p in enumerate(self.both):                      # world +4Ch: the players, +A5h: the civilization
            if p('s.wrapper') and p('n.read(n.u(n.u(n.u(n.u(n.at) + 0x420) + 0x4C) + %d) + 0xA5, 1)[0]' % (4 * i + 4)) == 2: raise Gungans
        for p in self.both: p('n.often()')
        self.before = [p('n.state()')['bad_turn'] for p in self.both]      # anything, until there is a difference

    def play(self, seconds, also=None, least=0):
        """both players choose units and send them somewhere. least: up to a minute longer, until so many turns
        were compared: a match starts with long turns, and slower PCs and Wine stay there longer"""
        random.seed(1); end = time.time() + seconds; n = 0; self.turns = {}; self.wrong = []
        while time.time() < end or len(self.turns) < least and time.time() < end + 60:
            for i, p in enumerate(self.both):
                p.send('(move(%s), _button(2), move(%s), _button(4), move(%s), _button(8), _button(16))' % (spot(500, 250), spot(3300, 1450), spot(random.randint(300, 3500), random.randint(150, 1500))))
            for p in self.both: p.answer()
            if also: also(n)
            n += 1; time.sleep(.6); self.look()

    def look(self):
        states = [p('n.state()') for p in self.both]
        if None in states: return
        turns, wrong = netstate.compare(states)
        for t in turns: self.turns[t] = 1
        self.wrong += [w for w in wrong if w not in self.wrong]
        self.states = states

    def same(self, least):
        check('the same world on %s PCs, compared %d times' % ('both' if len(self.both) == 2 else 'all %d' % len(self.both), len(self.turns)), not self.wrong and len(self.turns) >= least, self.wrong[:6])
        check('the engine agrees', all(s['good'] and s['bad_turn'] == b for s, b in zip(self.states, self.before)), self.states)
        # Each player takes every new length that the host sends. The last one may still be on its way, and who is left
        # alone after a match goes on with lengths of its own. The turns are not compared: the log notes short ones a little late
        logs = [[(re.findall(r'turns of (\d+) ms from turn (\d+)', part), re.search(r'network game: over at turn (\d+)', part)) for part in self.log(i).split('network game: started')[1:]]
                for i, p in enumerate(self.both) if not p('s.wrapper')]
        for one in logs[1:]:
            check('as many matches in both logs', len(one) == len(logs[0]), (len(logs[0]), len(one)))
            for n, ((x, end_x), (y, end_y)) in enumerate(zip(logs[0], one)):
                until = min([int(e.group(1)) for e in (end_x, end_y) if e] or [s['turn'] for s in self.states]) - 10
                k = min(len(x), len(y))
                check('the same turn lengths' + (', match %d' % (n + 1) if len(one) > 1 else ''), [l[0] for l in x[:k]] == [l[0] for l in y[:k]] and all(int(l[1]) > until for l in x[k:] + y[k:]), (until, x[:9], y[:9]))

    def log(self, i): return '\n'.join(l.split('] ', 1)[-1] for l in self.both[i]('s.log()').splitlines())


def settings():
    """one player with everything on, the other with nothing"""
    with Match(ALL, FEW) as m:
        m.room(); m.start()

        def also(n):
            m.a('wheel(%d)' % (-1 if n % 8 < 4 else 1))
            m.a('key(%d)' % (0x25 + n % 4))
            if n == 6: m.a("grab().save('net_a.png')"); m.b("grab().save('net_b.png')")
        m.play(30, also); m.same(10)
        check('the mouse is locked to the game', m.a("struct.unpack_from('<5i', Agent.memory, 12)")[4])
        for i in (0, 1):
            check('started, in the log', 'network game: started, this is player %d; 2 people, 1 computer players' % (i + 1) in m.log(i), m.log(i)[-900:])
        check('no autosave in a network game', not re.search(r'^autosave \d', m.log(0), re.M))


def unmodded():
    """one player with the mod but the turns of the original, the other with another ddraw.dll and the game as it was made"""
    other = os.path.join(gamelib.ROOT, '..', '_wrappers', 'Game_cnc')
    if not os.path.exists(os.path.join(other, 'ddraw.dll')): print('  left out: no copy of the game with another ddraw.dll'); return
    with Match(dict(ALL, Fixes__FastTurns=0), dict(wrapper=other, wrapper_ini={'renderer': 'gdi'})) as m:
        m.room(); m.start(); m.play(30); m.same(10)


def versions():
    """the 4 GB copy of one player, the Steam version of the other"""
    names = []
    for i in (1, 2):
        os.environ['SWGB_GAME'] = gamelib.GAME = os.path.join(HOME, str(i), 'Game')
        if i == 1: names.append(gamelib.launched('battlegrounds_x1.exe', '4gb'))
        else:
            gamelib.standin(os.path.join(gamelib.GAME, 'battlegrounds_x1.exe'), os.path.join(gamelib.GAME, 'steamlike_x1.exe'))
            names.append('steamlike_x1.exe')
    print('  ' + ' and '.join(names))
    with Match(ALL, exe=names) as m: m.room(); m.start(); m.play(28); m.same(7)


def base():
    """the base game, also with a player who is away"""
    with Match(ALL, FEW, exe=('Battlegrounds.exe',) * 2) as m:
        m.room(); m.start(); m.play(20); m.b('Agent.away(True)'); time.sleep(1); ms = turns(m.a, 5); m.b('Agent.away(False)')
        check('short turns, also while a player is away: %.0f ms' % ms, ms < 200)
        if m.b('n.screen()') != 'Game Screen': m.b('key(0x1B)')
        m.play(8); m.same(7)


def gungans():
    """A fault of the original game: a building's own ground was under it only on its owner's PC while the map was made.
    Gungans have shallow water there, and on this map the map maker tries a fish on their command center, so without
    src/ddraw/mapground.cpp the worlds differ from the first turn. Once with both players, once against one without the mod."""
    other = os.path.join(gamelib.ROOT, '..', '_wrappers', 'Game_cnc')
    for b in [FEW] + [dict(wrapper=other, wrapper_ini={'renderer': 'gdi'})] * os.path.exists(os.path.join(other, 'ddraw.dll')):
        with Match(ALL, b, exe=('Battlegrounds.exe',) * 2) as m:
            m.room(); m.start(number=4); m.play(8); m.same(2)
            check('the own building got its ground after the map', 'then the ground under 1 of 1 own buildings' in m.log(0), m.log(0)[-600:])


class Unlucky:
    """gives the start of a match the highest random number, 32767, as the first one for mixing the players"""
    PLACES = {'battlegrounds_x1.exe': (0x519E7F, 0x519EED, 0x632BF2), 'Battlegrounds.exe': (0x51863F, 0x5186AD, 0x62EE82)}      # before and after the mixing; the end of rand()

    def __init__(self, p, exe):
        before, after, end = self.PLACES[exe.replace('_x2', '_x1')]; old = p('n.read(%d, 6)' % after)
        assert p('n.read(%d, 5)' % before) == b'\xBD\x0A\0\0\0' and old[:2] == b'\x8B\x0D' and p('n.read(%d, 9)' % end) == bytes.fromhex('C1F81025FF7F0000C3')
        p('setattr(n, "page", C.c_void_p(kernel.VirtualAllocEx(C.c_void_p(n.h), None, C.c_size_t(4096), 0x3000, 0x40)).value)')
        self.p = p; page = self.page = p('n.page'); flag, used = (struct.pack('<I', page + x) for x in (0x800, 0x804))
        put = lambda at, code: p('n.write(%d, %r)' % (at, code))
        to = lambda at, target, op: bytes([op]) + struct.pack('<i', target - at - 5)
        put(page, b'\xC7\x05' + flag + b'\1\0\0\0' + b'\xBD\x0A\0\0\0\xC3')                 # flag = 1; mov ebp,10
        put(page + 0x40, b'\xC7\x05' + flag + b'\0\0\0\0' + old + b'\xC3')                     # flag = 0; what was there
        put(page + 0x80, b'\x83\x3D' + flag + b'\0\x74\x16' + b'\xC7\x05' + flag + b'\0\0\0\0' + b'\xFF\x05' + used + b'\xB8\xFF\x7F\0\0\xC3' + bytes.fromhex('C1F81025FF7F0000C3'))
        put(before, to(before, page, 0xE8)); put(after, to(after, page + 0x40, 0xE8) + b'\x90'); put(end, to(end, page + 0x80, 0xE9))

    def used(self): return self.p('n.u(%d)' % (self.page + 0x804))


def unlucky(exe='battlegrounds_x1.exe', folder='Game'):
    """A fault of the original game: with the highest random number, mixing the players for random teams went past the end of
    its list and the game crashed, about once in 1600 starts (ApplyShuffle in src/ddraw/patches.cpp)"""
    with Match(ALL, FEW, exe=(exe,) * 2, folder=folder) as m:
        m.room(); all_ = [Unlucky(p, exe) for p in m.both]; m.start(); m.play(8); m.same(2)
        check('the highest number came, and the match started', any(u.used() for u in all_), [u.used() for u in all_])


def unlucky_base(): unlucky('Battlegrounds.exe')


def unlucky_ef(): with_ef(lambda: unlucky('battlegrounds_x2.exe', 'EF'))


def with_ef(play):
    gamelib.EfRegistry.set({}) if not os.environ.get('SWGB_EF_HELD') else None
    held, os.environ['SWGB_EF_HELD'] = os.environ.get('SWGB_EF_HELD'), '1'
    try: play()
    finally:
        if not held: del os.environ['SWGB_EF_HELD']; gamelib.EfRegistry.restore()


def ef():
    def play():
        with Match(ALL, FEW, exe=('battlegrounds_x2.exe',) * 2, folder='EF') as m: m.room(); m.start(); m.play(30); m.same(10)
    with_ef(play)


def noanswer(folder='Game', exe='battlegrounds_x1.exe'):
    """the host's game stands still when somebody joins: DirectPlay connects, but the list of players never comes.
    That took until Esc. Now the player is back in the menu after 30 seconds (and some 5 until DirectPlay gives
    up on the host), and can join later"""
    thread = '(lambda k, h: (k.%s(h), k.CloseHandle(h))[0])(C.windll.kernel32, C.windll.kernel32.OpenThread(2, 0, user.GetWindowThreadProcessId(C.c_void_p(Agent.main() if BACKGROUND else user.GetForegroundWindow()), None)))'
    with Match(ALL, dict(FEW, Debug__Log=1, Display__Renderer='d3d11'), exe=(exe,) * 2, folder=folder) as m:      # the software renderer is not in pictures of a hidden desktop
        m.look_for(); m.menu(); m.create(); b = m.both[1]
        m.a(thread % 'SuspendThread')
        try:
            for _ in range(15):                                # its list of games is filled every few seconds
                if b('n.screen()') == 'Main Menu': b('(s.menu(292, 413), time.sleep(1))')
                waits = b("(s.menu(560, 236), s.menu(603, 403), n.wait('Status Screen', 1.5))[2]"); t = time.time()
                if waits: break
            check('waits for the room', waits, b('n.screen()'))
            time.sleep(20); check('still waits after 20 s', b('n.screen()') == 'Status Screen', b('n.screen()'))
            back = b("n.wait('Main Menu / OKDialog', 25)"); t = time.time() - t; time.sleep(.5); b("grab().save('noanswer%s.png')" % ('_ef' * (folder == 'EF')))
            check('back in the menu after %.0f s' % t, back and 28 < t < 48, b('n.screen()') + '\n' + m.log(1)[-900:])
        finally: m.a(thread % 'ResumeThread')
        if not back: return
        time.sleep(3); b('(s.menu(400, 330), time.sleep(1))'); m.join()
        check('and can join later', b('n.screen()') == 'MP Setup Screen', b('n.screen()'))


def noanswer_base(): noanswer(exe='Battlegrounds.exe')


def noanswer_ef(): with_ef(lambda: noanswer('EF', 'battlegrounds_x2.exe'))


def join_ef():
    """Expanding Fronts makes its own program jump into the middle of an instruction, 0x4373C3, on the host's PC when
    somebody joins. Now and then that crashed (ApplyJoin in src/ddraw/patches.cpp). Here there is an instruction that
    always crashes: the host must not get there"""
    def play():
        with Match(ALL, FEW, exe=('battlegrounds_x2.exe',) * 2, folder='EF') as m:
            m.a("n.wait('Main Menu', 10)"); m.a('n.write(0x4373C3, bytes([0x0F, 0x0B]))'); m.room()
            check('the other player is in the room, and the host still runs', m.a('n.screen()') == 'MP Setup Screen', m.a('n.screen()'))
    with_ef(play)


def view(p):
    """how many pixels of the battlefield a player sees, from the log of the mod"""
    log = p('s.log()'); sizes = re.findall(r"zoom: (?:display|the game's own size) (\d+)x(\d+)", log); zooms = re.findall(r'limited view, (\d+)%-(\d+)%', log)
    if not sizes or not zooms: return 0
    w, h = map(int, sizes[-1]); return w * (h - (200 if 'panel of 200' in log else 250)) / (int(zooms[-1][0]) / 100) ** 2


def rule(folder='Game', exe='battlegrounds_x1.exe', own=False):
    """the host wants the same camera for all: players with other screens, with and without zoom"""
    want = 1366 * (768 - (200 if own else 250))          # the height of the panel in Expanding Fronts and in the original
    large = {'Display__GameWidth': 1920, 'Display__GameHeight': 1080}; small = dict(FEW, Display__GameWidth=1280, Display__GameHeight=720, Display__Renderer='d3d11')     # the software renderer is not in pictures of a hidden desktop
    # without CameraForAll (or with nothing there) it is a rule for all, as in 2.1.6 and before
    with Match(dict(ALL, Zoom__Camera='1366x768', Zoom__CameraForAll='' if own else 1), large, exe=(exe,) * 2, folder=folder, more=[small]) as m:
        m.room(); m.start(0); m.play(18); m.same(3)
        for i, p in enumerate(m.both):
            print('  player %d: %.0f pixels' % (i + 1, view(p))); p("grab().save('camera_%d%s.png')" % (i + 1, '_ef' * own))
            check('player %d has a picture' % (i + 1), p('any(grab(0, SH // 4, SW, 40).data[1::4])'))
        # the third one has no larger picture to zoom out in, unless it is EF's own size
        for i in (0, 1): check('player %d sees as much as with 1366x768' % (i + 1), .97 < view(m.both[i]) / want < 1.03, m.log(i)[-900:])
        check('player 3 does not see more', 0 < view(m.both[2]) < want * 1.03, m.log(2)[-900:])
        check('the host knows that all have it', 'camera: all players have it' in m.log(0), m.log(0)[-900:])
        for i, p in enumerate(m.both): p('(key(0x79), time.sleep(1.5))'); print('  ', p('n.screen()')); p("grab().save('camera_%d_menu%s.png')" % (i + 1, '_ef' * own))
        m.look(); check('still the same world', not m.wrong, m.wrong[:6])


def ownview():
    """the host chose the view only for themselves: the others keep theirs, and nobody is told anything"""
    with Match(dict(ALL, Zoom__Camera='1366x768', Zoom__CameraForAll=0), {'Display__GameWidth': 1920, 'Display__GameHeight': 1080, 'Zoom__Enabled': 1}) as m:
        m.room(); m.start(0); m.play(18); m.same(3)
        for i, p in enumerate(m.both): p("grab().save('own_view_%d.png')" % (i + 1))
        check('the host sees as much as with 1366x768', .97 < view(m.a) / (1366 * (768 - 250)) < 1.03, m.log(0)[-900:])
        check('player 2 keeps the own view', 'limited' not in m.log(1) and 'same camera' not in m.log(1).lower().split('screen: game screen')[-1], m.log(1)[-900:])
        check('the host asks nobody', not re.search('camera: (all players|not checked|player)', m.log(0)), m.log(0)[-900:])
        # anybody can type the line that gives all the same view: it only counts from the host
        m.b("(key(0x0D), time.sleep(.7), text('Same camera for all players: 1024x720 (SWGB Modern)', True), time.sleep(.3), key(0x0D), time.sleep(2))")
        m.a("grab().save('own_view_typed.png')"); print('   host number %s' % m.a('n.u(n.u(n.u(n.at) + 0x1B4) + 0x200C)'))
        check('a player who types the rule changes nothing', 'as the player who created the game wants it' not in m.log(0), m.log(0)[-900:])


def rule_ef(): with_ef(lambda: rule('EF', 'battlegrounds_x2.exe', True))


def scroll(folder='Game', exe='battlegrounds_x1.exe'):
    """the map scrolls evenly for both players. The game doesn't wait for the screen here, so what counts are the
    pictures that the presenter took (shown.csv). They moved 32, 16, 32, 16 pixels, and half as fast again"""
    def shown(i):
        rows = [l.split(',') for l in open(os.path.join(HOME, str(i + 1), folder, 'shown.csv')).read().splitlines()]
        return [(float(r[0]), int(r[1]), int(r[2])) for r in rows if len(r) == 3]
    with Match(dict(Debug__CameraTrace=1), dict(ALL, Debug__CameraTrace=1), exe=(exe,) * 2, folder=folder) as m:
        m.room(); m.start(0); m.play(8)
        for i, p in enumerate(m.both):
            middle = 'move(%s)' % spot(1920, 880)
            ways = {'mouse right': ('move(%s)' % spot(3839, 980), middle), 'mouse left': ('move(%s)' % spot(0, 980), middle), 'key down': ('key(0x28, True)', 'key(0x28, False)'), 'key up': ('key(0x26, True)', 'key(0x26, False)')}
            other = {'mouse right': 'mouse left', 'mouse left': 'mouse right', 'key down': 'key up', 'key up': 'key down'}
            for name in ways:
                for again_ in range(3):                        # a busy PC can be late for once, and the edge of the map can be near
                    if again_: p('(%s, time.sleep(.8), %s, time.sleep(.3))' % ways[other[name]])
                    start = len(shown(i)); p('(%s, time.sleep(.8), %s, time.sleep(.3))' % ways[name]); r = shown(i)[start:]
                    steps = [max(abs(b[1] - a[1]), abs(b[2] - a[2])) for a, b in zip(r, r[1:])]; moving = [n for n, d in enumerate(steps) if d]
                    if not moving: usual = same = speed = 0; continue
                    cut = steps[moving[0]:moving[-1] + 1]; usual = max(set(cut), key=cut.count); same = cut.count(usual) / len(cut)
                    speed = 1000 * sum(cut) / (r[moving[-1] + 1][0] - r[moving[0]][0])
                    if usual and same > .9 and 780 < speed < 1050: break
                check('player %d, %s: %d pictures, %d pixels in %.0f%% of them, %.0f pixels per second' % (i + 1, name, len(moving), usual, same * 100, speed),
                      len(moving) >= 30 and usual and same > .9 and 780 < speed < 1050, steps)
        m.look(); m.same(3)


def scroll_ef(): with_ef(lambda: scroll('EF', 'battlegrounds_x2.exe'))


def crowd(players, computers, seconds=30, least=12, **match):
    """8 players on a map made for them. Each has other settings than the one before"""
    some = [ALL, FEW, dict(Enhancements__HDText=1), dict(Zoom__Enabled=1)]
    with Match(*(some * 2)[:2], more=(some * 2)[2:players], **match) as m:
        t = time.time(); m.room(); print('  %d players in the room after %.0f s' % (players, time.time() - t))
        m.large(); m.start(computers)
        for i in range(players):
            check('player %d knows who plays' % (i + 1), '%d people, %d computer players' % (players, computers) in m.log(i), m.log(i)[-600:])
        m.play(seconds, least=least); m.same(least)
        t = time.time(); a = [p("(n.state()['turn'], s.used(), n.u(n.u(n.u(n.at) + 0x420) + 0x10))") for p in m.both]; m.play(10)
        b = [p("(n.state()['turn'], s.used(), n.u(n.u(n.u(n.at) + 0x420) + 0x10))") for p in m.both]; t = time.time() - t
        print('  %.0f ms per turn, pace %.2f, processor time of each game: %s %%' % (1000 * t / (b[0][0] - a[0][0]), (b[0][2] - a[0][2]) / 1000 / t, ' '.join('%.0f' % (100 * (y[1] - x[1]) / t) for x, y in zip(a, b))), flush=True)
        for i in range(players):
            check('player %d: nobody left, no wait, nothing lost' % (i + 1), not re.search(r'waiting for the other|changed from|OUT OF SYNC', m.log(i)), [l for l in m.log(i).splitlines() if 'network game' in l][-12:])
        if not bad: m.a("grab().save('multiplayer_%d_and_%d.png')" % (players, computers))


def eight(): crowd(8, 0)
def four(): crowd(4, 4)
def two(): crowd(2, 6)


def line():
    """a bad line: 150 to 225 ms each way, and 3 of 100 packets get lost. With the turns of the original"""
    with Match(dict(ALL, Fixes__FastTurns=0), FEW, line='150,3') as m:
        m.room(); m.start(); m.play(45); m.same(8)


def saved(folder='Game', **match):
    """one player saves, which saves on both PCs; both leave, restore that game and play on"""
    with Match(ALL, folder=folder, **match) as m:
        m.room(); m.start(); m.play(8); m.same(2)
        m.a('key(0x79)'); time.sleep(1); m.a('click(%s)' % spot(1936, 980))
        check('Save Game', m.a("n.wait('Multiplayer Save Game Screen', 5)"), m.a('n.screen()')); time.sleep(.5)
        m.a("(text('NETZ'), time.sleep(.3), click(int(.222 * SW), int(.948 * SH)))"); at = m.a('n.state()')['time']; time.sleep(2)
        check('saved on both PCs', len(glob.glob(os.path.join(HOME, '[12]', folder, 'SaveGame', 'Multi', 'netz.ms?'))) == 2)
        m.play(5); m.same(1)
        check('both players are back in the main menu', leave(m.a) and leave(m.b))
        m.restore(); m.begin(); now = [p('n.state()')['time'] for p in m.both]
        check('the battle goes on where it was saved', all(at - 1500 <= t < at + 9000 for t in now), (at, now))
        m.play(15); m.same(4)


def difference():
    """does this test, and the mod's log, notice when the worlds are not the same?"""
    with Match() as m:
        m.room(); m.start(0); m.play(12); m.same(3)
        moved = m.b('n.nudge()'); m.play(3); m.b('n.plant()'); m.play(15)
        check('the test notices', m.wrong)
        found = netlogs.compare(m.log(0), m.log(1)); step = found['first different step']
        check('the two logs show the first different step', found['steps compared'] > 100 and step and 0 <= step - moved < 300, (moved, found))
        early = re.sub(r'( %d:)[0-9a-f]{8}' % (step - 3000), r'\g<1>00000000', m.log(1)); again = netlogs.compare(m.log(0), early)
        check('also when one PC looked at an earlier step too soon', again['first different step'] == step and again['different before that, then the same again'], again)
        check('and the unit', found['units that differ'], found)
        check('and that the orders were the same', not found['orders that differ'], found['orders that differ'])
        for i in (0, 1):
            log = m.log(i)
            check('the log of player %d says so, and what' % (i + 1), 'network game: OUT OF SYNC at turn' in log and re.search(r'  different: (world|players \d)', log), log[-1500:])
    with Match() as m:
        m.room(); m.start(0); m.play(8); m.same(2)
        at = m.b('n.reroll()'); m.play(8); found = netlogs.compare(m.log(0), m.log(1))['random numbers differ']
        check('the logs show the first step with another random number', found and 0 <= found['first step'] - at < 300, (at, found))
        check('and who drew one in the step before', found and '61f9c1' in found.get('one player', []) and '61f9c1' in found.get('the other', []), found)


def kill(p, pid):
    """The game of p ends without a word. Its ports stay taken: a game of another match that got one of them would
    answer DirectPlay's question whether p is still there with "you are not in this session", and that ends the match"""
    table = subprocess.run(['netstat', '-ano'], capture_output=True, text=True).stdout if not gamelib.WINE else ''
    ports = {(l.split()[0], *l.split()[1].rsplit(':', 1)) for l in table.splitlines() if l.split()[-1:] == [str(pid)]}
    p('s.p.kill()'); held = []
    for kind, address, port in ports:
        if port == '47624' or '[' in address: continue         # that one is everybody's, see Door
        k = socket.socket(socket.AF_INET, socket.SOCK_DGRAM if kind == 'UDP' else socket.SOCK_STREAM)
        k.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        for _ in range(20):                                    # the game needs a moment to end
            try: k.bind((address, int(port))); held.append(k); break
            except OSError: time.sleep(.1)
        else: print('  port %s stays free' % port); k.close()
    return held


def vanished():
    """the game of one player ends without a word"""
    with Match(ALL) as m:
        m.room(); m.start(); m.play(6); held = kill(m.b, m.pids[1]); at = m.a('n.state()')['turn']
        # the players are asked what to do: go on. That happens when DirectPlay gives the other one up
        gone, voted = time.time(), False
        while time.time() < gone + 150:
            if not voted and m.a('n.screen()').endswith('Vote System Dialog'): time.sleep(1); m.a('click(%s)' % spot(2010, 1218)); voted = True
            if m.a('n.state()')['turn'] > at + 6: print('  went on after %.0f s' % (time.time() - gone)); break
            time.sleep(1)
        else: check('the battle goes on without them', False, m.a('n.screen()'))
        check('the mouse is locked again', m.a("(time.sleep(.5), struct.unpack_from('<5i', Agent.memory, 12))[1]")[4])
        log = m.log(0)
        for text in ('waiting for the other players at turn', 'player 2 changed from 2', 'went on after'): check('in the log: ' + text, text in log, log[-1500:])


def host():
    """the game of the player who created the match ends without a word: another PC decides about the turns then"""
    with Match(ALL, dict(Enhancements__HDText=1), more=[dict(Zoom__Enabled=1)]) as m:         # the same resolution: all vote
        m.room(); m.start(0); m.play(10); m.same(3); held = kill(m.a, m.pids[0]); left = m.both[1:]; at = left[0]('n.state()')['turn']
        gone, voted, on = time.time(), set(), False
        while time.time() < gone + 150 and not on:
            for i, p in enumerate(left):
                if i not in voted and p('n.screen()').endswith('Vote System Dialog'): time.sleep(1); p('click(%s)' % spot(2010, 1218)); voted.add(i)
            on = all(p('n.state()')['turn'] > at + 6 for p in left); time.sleep(1)
        check('the battle goes on without the host, after %.0f s' % (time.time() - gone), on, [p('n.screen()') for p in left])
        m.both, before = left, m.before; m.before = before[1:]
        time.sleep(8); ms = turns(left[0], 6); speed = pace(left[0], 6)
        m.play(8); m.same(4)
        print('  %.0f ms per turn, pace %.2f' % (ms, speed), [re.findall(r'turns of \d+ ms \(.*', m.log(i))[-2:] for i in (0, 1)])
        if not gamelib.WINE: check('rooms can still be found after the game that opened the first one has ended', Helper.runs())
        check('short turns again: %.0f ms' % ms, ms < 100); check('the pace of the original: %.2f' % speed, 1.05 < speed < 1.16)


def turns(p, seconds):
    """how long a turn takes, in ms"""
    a = p("(time.time(), n.state()['turn'])"); time.sleep(seconds); b = p("(time.time(), n.state()['turn'])")
    return 1000 * (b[0] - a[0]) / max(b[1] - a[1], .1)


def pace(p, seconds):
    """game time per second, without the factor of the speed setting. The original's is 1.11 with its shortest turns"""
    at = "(lambda w: (time.perf_counter(), n.u(w + 0x10), struct.unpack('<f', n.read(w + 0x24, 4))[0]))(n.u(n.u(n.at) + 0x420))"
    a = p(at); time.sleep(seconds); b = p(at)
    return (b[1] - a[1]) / 1000 / (b[0] - a[0]) / b[2]


def away():
    """a player is in another program for a while: the others don't wait. The original gets one step per
    timer message then, which made the turns of the second player here take 420 ms"""
    with Match(ALL, FEW) as m:
        m.room(); m.start(0); m.play(16)
        for i, (p, other) in enumerate((m.both, m.both[::-1])):
            p('Agent.away(True)'); time.sleep(1); ms = turns(other, 6)
            check('player %d is away and the battle goes on, %.0f ms per turn' % (i + 1, ms), ms < 200)
            check('in the log', 'goes on while the player is in another program' in m.log(i), m.log(i)[-600:])
            p('Agent.away(False)'); time.sleep(1)
            if p('n.screen()') != 'Game Screen': p('key(0x1B)'); time.sleep(.5)
            check('back in the battle', p('n.screen()') == 'Game Screen', p('n.screen()'))
        m.play(10); m.same(3)


def menu(folder='Game', exe='battlegrounds_x1.exe'):
    """a player opens the menu, the chat window, and is in another program: the battlefield goes on moving, as the
    player had zoomed it, and nobody waits. The original draws nothing of it until the player is back"""
    with Match(dict(ALL, Zoom__Start=120), dict(ALL, Zoom__Start=120), exe=(exe,) * 2, folder=folder) as m:
        m.room(); m.start(0); m.play(12); b = m.b
        b("look = lambda sec: (lambda end, film: ([film.append(grab(0, SH // 30, SW, SH // 2).data) for _ in iter(lambda: time.time() < end, False)], sum(x != y for x, y in zip(film, film[1:])))[1])(time.time() + sec, [])")
        usual = pace(m.a, 4)
        for what, begin, back in (('the menu is open', 'key(0x79)', 'key(0x1B)'), ('the chat window is open', 'click(%s)' % spot(3736, 1930), 'key(0x1B)'),
                                  ('in another program', 'Agent.away(True)', "(Agent.away(False), time.sleep(1), n.screen() == 'Game Screen' or key(0x1B))")):
            b('(%s, time.sleep(1.2))' % begin); b.send('look(5)'); speed = pace(m.a, 4); ms = turns(m.a, 1.5); new = b.answer()
            b("grab().save('menu%s_%s.png')" % ('_ef' * (folder == 'EF'), what.split()[-2])); where = b('n.screen()')
            check('player 2, %s: %d new pictures' % (what, new), new > 3, where)
            check('... %s' % where, where != 'Game Screen')
            check('... and the other goes on at the same speed: %.2f of %.2f, %.0f ms per turn' % (speed, usual, ms), speed > .97 * usual)
            b('(%s, time.sleep(1))' % back); check('... back in the battle', b('n.screen()') == 'Game Screen', b('n.screen()'))
        # away without the menu, and the pointer at the edge of the screen: the map stays where it is
        b('(Agent.away(True), time.sleep(1), key(0x1B), time.sleep(1))'); where = b('n.screen()'); near = '(lambda g: [g.data[i:i + 3] for i in range(0, len(g.data), 404)])(grab(SW // 10, SH // 10, SW // 2, SH // 2))'
        first = b(near); b('(move(SW - 1, SH // 3), time.sleep(2.5))'); then = b(near); stays = sum(x == y for x, y in zip(first, then)) / len(first)
        check('player 2, in another program, no menu: the map does not scroll, %.0f%% of it is the same' % (100 * stays), stays > .6 and where == 'Game Screen', where)
        b("(move(SW // 2, SH // 3), Agent.away(False), time.sleep(1), n.screen() == 'Game Screen' or key(0x1B), time.sleep(1))")
        m.play(4); m.same(3)


def menu_base(): menu(exe='Battlegrounds.exe')
def menu_ef(): with_ef(lambda: menu('EF', 'battlegrounds_x2.exe'))


def resent(log):
    """from the last line about it: how many messages there were, and how many were sent again"""
    rows = re.findall(r'network game: after \d+ s: (\d+) messages, (\d+) sent again', log)
    return tuple(map(int, rows[-1])) if rows else (0, 0)


def lost():
    """3 of 100 packets get lost, and all others in the next 30 ms, as in a Wi-Fi. The engine waits for more than
    half a second then: turns of 500 to 700 ms. With the mod, it must hardly be seen, and with one player who has it, less"""
    plain = os.path.join(gamelib.ROOT, '..', '_wrappers', 'Game_cnc')
    for other, most in ((FEW, 200), (dict(wrapper=plain, wrapper_ini={'renderer': 'gdi'}), 400)):
        if 'wrapper' in other and not os.path.exists(os.path.join(plain, 'ddraw.dll')): print('  left out: no copy of the game with another ddraw.dll'); continue
        with Match(ALL, other, line='20,3,30') as m:
            m.room(); m.start(0); m.play(14); ms = m.a('n.longest(25)'); m.look(); m.same(4)
            print('  %s: longest turns %s ms;' % ('one player with the mod' if 'wrapper' in other else 'both with the mod', ms), re.findall(r'after \d+ s: .*', m.log(0)))
            check('a lost message does not stop the game: %d ms' % ms[1], ms[1] < most, m.log(0)[-900:])      # not the longest one: a game can hang for once


def begins():
    """a far player on a bad line: after the first turns of 900 ms the length must fit at once, not after ten long ones"""
    for _ in range(3):                                         # a message lost in the first turns can still make it longer
      with Match(ALL, FEW, line='150,3') as m:
        m.room(); m.start(0)
        ms = m.a("""(lambda turn, at: (at(12), time.perf_counter(), at(22), time.perf_counter()))(
            lambda: n.state()['turn'], lambda t: [time.sleep(.01) for _ in range(4000) if n.state()['turn'] < t])[1::2]""")
        ms = (ms[1] - ms[0]) * 100; m.play(8); m.look(); m.same(3)
        print('  turns 12 to 22: %.0f ms each;' % ms, re.findall(r'turns of (\d+) ms \(', m.log(0)))
        log = m.log(0)[-900:]
      if ms < 300: break
    check('the first turns fit the line: %.0f ms' % ms, ms < 300, log)


def overlap():
    """the host changes the length of the turns twice in a row. The engine drops a change that arrives while the last one
    hasn't begun, and that player goes on with other turns than the rest. So a player who gets the host's messages late,
    just before the first change begins, must not miss the second one"""
    pending = "(n.state()['turn'], n.u(n.u(n.u(n.u(n.at) + 0x1B4) + 0x15FC) + 0x140))"
    with Match(ALL, FEW, line='150,0') as m:
        m.room(); m.start(0)
        first = 0; end = time.time() + 30
        while time.time() < end:
            turn, change = m.a(pending)
            if change and turn == change - 1 and m.b(pending)[1] == change: first = change; break
            time.sleep(.01)
        m.a("struct.pack_into('<i', Agent.memory, 340, 1)"); time.sleep(1.2); m.a("struct.pack_into('<i', Agent.memory, 340, 0)")
        check('the messages were held back before turn %d, in which the first change began' % first, first, m.log(0)[-900:])
        m.play(8); m.same(3)
        print('  the host changed the length %d times' % len(re.findall(r'turns of \d+ ms \(', m.log(0))))      # once, if its first guess was good


def fast(line=None, all_=False):
    """FastTurns, against a player without the mod: orders are carried out sooner, soon after the start,
    and the game runs as fast as the original, not faster"""
    plain = os.path.join(gamelib.ROOT, '..', '_wrappers', 'Game_cnc')
    other = dict(wrapper=plain, wrapper_ini={'renderer': 'gdi'}) if not all_ and os.path.exists(os.path.join(plain, 'ddraw.dll')) else FEW
    with Match(ALL, other, line=line) as m:
        m.room(); m.start(); time.sleep(8)
        start = turns(m.b, 4); m.play(30); m.same(8 if line else 15); later = turns(m.b, 6)
        for _ in range(3):                                     # a busy PC can only slow the game down, and not for long
            speed = pace(m.a, 6)
            if speed > 1.05: break
        count = "(struct.unpack_from('<i', Agent.memory, 324)[0], n.state()['turn'])"
        a = m.b(count); time.sleep(5); b = m.b(count); each = (b[0] - a[0]) / (b[1] - a[1])
        print('  %.0f ms per turn after 8 s, later %.0f ms, pace %.2f;' % (start, later, speed), re.findall(r'turns of (\d+) ms \(', m.log(0)))
        check('short turns', (start < 100 and later < (55 if all_ else 80)) if not line else later < 700, (start, later))
        check('the pace of the original', (.95 if line else 1.05) < speed < 1.16, speed)
        check('knows who has the mod', ('player 2 has this mod' in m.log(0)) == (other is FEW), m.log(0)[-900:])
        # a turn message, a check of the world now and then, and nothing to confirm them: 2.5 with that
        if all_: check('%.1f packets per turn, confirmations come with the turns' % each, each < 1.7 and all('confirms messages with the next turn' in m.log(i) for i in (0, 1)), m.log(0)[-900:])
        sent, again = resent(m.log(0))
        if line: check('lost messages are sent again on a bad line', sent and again, m.log(0)[-900:])
        else: check('nobody waited', 'waiting for' not in m.log(0), m.log(0)[-900:]); check('few messages are sent again in a local network: %d of %d' % (again, sent), sent and again < sent * .2, m.log(0)[-900:])


def fastall():
    """the same when everyone has the mod: turns that the original cannot make"""
    fast(all_=True)


def fastline():
    """the same with a bad line, see line(): the turns get longer by themselves"""
    fast('150,3')


def leave(p):
    """from a battle to the main menu"""
    end, last = time.time() + 60, None
    while time.time() < end:
        now, before = p('n.screen()'), last; last = now
        if now == 'Main Menu': return True
        do = {'Game Screen': 'key(0x79)', 'Game Screen / Menu Dialog': 'click(%s)' % spot(1936, 836), 'Game Screen / QuitGameDialog': 'click(%s)' % spot(1731, 1137),
              'Achievements Screen': 's.menu(709, 515)'}.get(now)
        if now == before == 'Game Screen / Menu Dialog': do = 'click(%s)' % spot(1936, 906)      # after a won battle the menu is shorter
        if do: p(do)
        time.sleep(.7)
    print('  stuck at ' + p('n.screen()')); return False


def again():
    """a player opens the menu, leaves, plays another network game, and then alone"""
    with Match(ALL) as m:
        for n in (1, 2):
            m.room(); m.start(0); m.play(5); m.same(1)
            check('the mouse is locked to the game of both players', all(p("struct.unpack_from('<5i', Agent.memory, 12)")[4] for p in m.both))
            # the second time by switching to another program (WM_ACTIVATEAPP), which opens the menu as well
            m.a('key(0x79)' if n == 1 else '(Agent.away(True), time.sleep(.5), Agent.away(False))')
            time.sleep(1); at = m.b('n.state()')['turn']; time.sleep(4)
            check('the menu of one player does not stop the battle' + (', opened by switching away' if n == 2 else ''), m.a('n.screen()') == 'Game Screen / Menu Dialog' and m.b('n.state()')['turn'] > at + 2, (m.a('n.screen()'), at))
            left = leave(m.a)
            if n == 1: time.sleep(4); check('the winner is not said to wait', 'the battle is over at turn' in m.log(1) and 'waiting for' not in m.log(1), m.log(1)[-600:])
            check('both players are back in the main menu', left and leave(m.b))
            check('the end is in the log', m.log(0).count('network game: over at turn') == n, [l for l in m.log(0).splitlines() if 'network game' in l])
        check('nobody waited for a player who had left', 'waiting for' not in m.log(1), [l for l in m.log(1).splitlines() if 'network game' in l])
        # The menu still shows the network games. If the click on Single Player got lost there, campaign() would click
        # on the Internet connection, which the game keeps: no later match would find its players.
        m.a('(s.player(), time.sleep(1), s.player(), time.sleep(.5))')
        try: m.a('s.campaign()')
        finally: Lan.write(': Clone Campaigns', Lan.NAMES[0], (Lan.TCP, winreg.REG_SZ))
        time.sleep(9)
        check('autosave works again when playing alone', re.search(r'^autosave \d', m.log(0), re.M), m.log(0)[-600:])


SCENARIOS = {f.__name__: f for f in (settings, eight, four, two, unmodded, versions, base, gungans, line, away, menu, menu_base, menu_ef, fast, fastall, fastline, lost, begins, overlap, difference, unlucky, unlucky_base, unlucky_ef, noanswer, noanswer_base, noanswer_ef, join_ef, saved, vanished, host, again, rule, ownview, rule_ef, scroll, scroll_ef, ef)}


if __name__ == '__main__':
    chosen = [a for a in sys.argv[1:] if a in SCENARIOS] or [n for n in SCENARIOS if n != 'ef' and not (gamelib.WINE and n == 'versions')]
    gamelib.Agent.build()                                      # once, not by both players
    os.makedirs(HOME, exist_ok=True)
    for i in range(1, 1 + max({'eight': 8, 'four': 4, 'host': 3, 'rule': 3, 'rule_ef': 3}.get(n, 2) for n in chosen)): gamelib.copies(os.path.join(HOME, str(i)), any(n.endswith('ef') for n in chosen))
    with Lan():
        for name in chosen:
            t = time.time(); print(name, flush=True)
            for _ in range(8):
                try: SCENARIOS[name](); break
                except Gungans: print('  the player without the mod has the Gungans: another match')
                except RuntimeError as e: check(name, False, e); break
            else: check(name + ': 8 times Gungans', False)
            print('  %.0f s' % (time.time() - t), flush=True)
    print('\n'.join(bad) if bad else 'ok')
    sys.exit(1 if bad else 0)
