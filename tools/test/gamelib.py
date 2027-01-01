"""Drives the real game for tests (Windows, Python standard library only).

Session(settings) installs the built DLLs and the settings into the test game
folder, starts the game and puts everything back afterwards. The player's own
settings are never used or changed; it refuses to run while a game is open.
SWGB_GAME = game folder (default: ../Game next to the repository, and
../_test_ef/Game for Expanding Fronts).
SWGB_BACKGROUND=1: the game runs beside the visible screen with a pointer and
keys of its own (agent.cpp), so that several run at once and the PC stays free.
"""
import ctypes as C
lazy import glob
lazy import json
lazy import mmap
import os
lazy import re
lazy import shutil
lazy import struct
lazy import subprocess
import sys
lazy import tempfile
import time
lazy import winreg
lazy import zlib

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
GAME = os.environ.get('SWGB_GAME') or (os.path.join(ROOT, '..', '_test_ef', 'Game') if any('_x2' in a for a in sys.argv) else os.path.join(ROOT, '..', 'Game'))
BACKGROUND = os.environ.get('SWGB_BACKGROUND') == '1'
BESIDE = BACKGROUND or os.environ.get('SWGB_BESIDE') == '1'         # other tests have games running too (run.py)
OUT = os.environ.get('SWGB_OUT') or os.path.join(tempfile.gettempdir(), 'swgbm-test')
os.makedirs(OUT, exist_ok=True)
# SWGB_SLOW=2: a PC on which the game needs longer to show things: the tests' pauses for it last twice as long
if SLOW := float(os.environ.get('SWGB_SLOW') or 0):
    _sleep = time.sleep
    time.sleep = lambda t: _sleep(t * SLOW if .2 <= t <= 3 else t)
user, gdi, kernel = C.windll.user32, C.windll.gdi32, C.windll.kernel32
user.SetProcessDpiAwarenessContext(C.c_void_p(-4))
SW, SH = user.GetSystemMetrics(0), user.GetSystemMetrics(1)
WINE = os.environ.get('SWGB_WINE') == '1'        # on Linux (wine.sh): one game at a time, on the screen; what it shows can't be read from outside
for f in (user.GetForegroundWindow, user.GetDC, gdi.CreateCompatibleDC, gdi.CreateDIBSection, gdi.SelectObject):
    f.restype = C.c_void_p


class _Key(C.Structure):
    _fields_ = [('vk', C.c_ushort), ('scan', C.c_ushort), ('flags', C.c_ulong), ('time', C.c_ulong), ('extra', C.c_void_p)]


class _Mouse(C.Structure):
    _fields_ = [('dx', C.c_long), ('dy', C.c_long), ('data', C.c_long), ('flags', C.c_ulong), ('time', C.c_ulong), ('extra', C.c_void_p)]


class _U(C.Union):
    _fields_ = [('k', _Key), ('m', _Mouse)]


class _Input(C.Structure):
    _fields_ = [('type', C.c_ulong), ('u', _U)]


_game = 0     # process id of the running test game


def _send(i):
    """Input goes only to the game (or a test's own window). Whatever else came to
    the front, a firewall or security prompt for example, must never be answered
    by a test: it stops instead. Releasing a key or button is always allowed."""
    release = i.u.k.flags & 2 if i.type == 1 else i.u.m.flags & 4
    if not release:
        end = time.time() + 1.5
        while True:
            pid = C.c_ulong()
            user.GetWindowThreadProcessId(C.c_void_p(user.GetForegroundWindow()), C.byref(pid))
            if pid.value and pid.value in (_game, os.getpid()): break
            if time.time() > end:
                raise RuntimeError('another window is in front (process %d): no input sent, test stopped' % pid.value)
            time.sleep(.05)
    user.SendInput(1, C.byref(i), C.sizeof(_Input))


def logged(name):
    """a file of the logs folder; versions before 2.0.4 wrote to the game's folder"""
    new, old = os.path.join(GAME, 'SWGBModern', 'logs', name), os.path.join(GAME, name)
    return new if os.path.exists(new) or not os.path.exists(old) else old


def no_log():
    for f in (os.path.join(GAME, 'SWGBModern', 'logs', 'SWGBModern.log'), os.path.join(GAME, 'SWGBModern.log')):
        if os.path.exists(f): os.remove(f)


class Agent:
    """the other side of agent.cpp: input for a game in the background, pictures of it"""
    DIR = os.path.join(ROOT, 'build', 'agent')
    at = (SW // 2, SH - 4)
    held = 0                                    # mouse buttons
    window = pid = None

    @classmethod
    def build(cls):
        if WINE: return                         # it comes with the tests
        src = [os.path.join(ROOT, 'tools', 'test', f) for f in ('agent.cpp', 'agent_start.cpp')]
        out = [os.path.join(cls.DIR, f) for f in ('agent.dll', 'agent_start.exe')]
        if all(os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(s) for s, o in zip(src, out)): return
        llvm = os.environ.get('LLVM_MINGW') or glob.glob(os.path.expandvars(r'%LOCALAPPDATA%\Microsoft\WinGet\Packages\MartinStorsjo.LLVM-MinGW*\llvm-mingw-*'))[0]
        os.makedirs(cls.DIR, exist_ok=True)
        for s, o, more in zip(src, out, (['-shared', '-luser32', '-ldxguid', '-luuid', '-lws2_32'], ['-municode'])):
            subprocess.run([os.path.join(llvm, 'bin', 'i686-w64-mingw32-clang++.exe'), '-O1', '-std=c++23', '-static', '-s', s, '-o', o, *more], check=True)

    def __init__(self, exe):
        """starts the game; the methods are those of subprocess.Popen that tests use"""
        self.build()
        env = dict(os.environ, **({} if BACKGROUND else {'SWGBM_AGENT': 'lock'}))
        out = subprocess.run([os.path.join(self.DIR, 'agent_start.exe'), os.path.join(self.DIR, 'agent.dll'), os.path.abspath(exe), 'NOSTARTUP'],
                             capture_output=True, text=True, errors='replace', cwd=GAME, env=env).stdout.strip()
        if not out.isdigit(): raise RuntimeError(out)
        self.pid = Agent.pid = int(out)
        kernel.OpenProcess.restype = C.c_void_p
        self._handle = kernel.OpenProcess(0x1F0FFF, 0, self.pid)
        self.together()
        if not BACKGROUND: return
        name = 'Local\\swgbm-agent-%d' % self.pid
        Agent.memory = mmap.mmap(-1, 4096, name); Agent.window = None
        Agent.pixels = mmap.mmap(-1, 8192 * 4320 * 4, name + '-picture')
        kernel.CreateEventW.restype = C.c_void_p
        Agent.ask, Agent.done = (C.c_void_p(kernel.CreateEventW(None, 0, 0, name + n)) for n in ('-ask', '-done'))
        move(*Agent.at)

    def together(self):
        """the game ends with this script, however that ends: Windows closes the job"""
        kernel.CreateJobObjectW.restype = C.c_void_p
        self._job = kernel.CreateJobObjectW(None, None)
        limits = bytearray(112 if C.sizeof(C.c_void_p) == 4 else 144)
        # KILL_ON_JOB_CLOSE. In a run with several network games, not what the game itself starts (SILENT_BREAKAWAY_OK):
        # Windows' helper for finding rooms (multiplayer.Helper) serves all matches, and ended with the match that had started it
        struct.pack_into('<I', limits, 16, 0x2000 | (0x1000 if os.environ.get('SWGB_RUN') else 0))
        if not kernel.SetInformationJobObject(C.c_void_p(self._job), 9, (C.c_char * len(limits)).from_buffer(limits), len(limits)) or \
           not kernel.AssignProcessToJobObject(C.c_void_p(self._job), C.c_void_p(self._handle)): raise RuntimeError('no job for the game: %d' % kernel.GetLastError())

    def poll(self):
        code = C.c_ulong(); kernel.GetExitCodeProcess(C.c_void_p(self._handle), C.byref(code))
        return None if code.value == 259 else code.value

    def kill(self): kernel.TerminateProcess(C.c_void_p(self._handle), 1)
    def wait(self): kernel.WaitForSingleObject(C.c_void_p(self._handle), 10000); return self.poll()

    @classmethod
    def main(cls):
        cls.window = struct.unpack_from('<I', cls.memory, 32)[0] or None
        return cls.window

    @classmethod
    def away(cls, yes):
        """the player is in another program, or comes back"""
        struct.pack_into('<i', cls.memory, 8, not yes)
        cls.post(cls.main(), 0x1C, not yes, 0x5157)

    @classmethod
    def post(cls, w, msg, wp, lp):
        user.PostMessageW(C.c_void_p(w), msg, C.c_void_p(wp & 0xFFFFFFFF), C.c_void_p(lp & 0xFFFFFFFF))

    @classmethod
    def mouse(cls, msg, data=0):
        struct.pack_into('<ii', cls.memory, 0, *cls.at)
        w, (x, y) = cls.main(), cls.at
        if not w: return
        user.ChildWindowFromPointEx.restype = C.c_void_p
        child = user.ChildWindowFromPointEx(C.c_void_p(w), C.c_longlong((y & 0xFFFFFFFF) << 32 | x & 0xFFFFFFFF), 1)      # name and chat lines
        if child and child != w and msg != 0x20A:
            p = (C.c_long * 2)(x, y); user.MapWindowPoints(C.c_void_p(w), C.c_void_p(child), p, 1); w, x, y = child, p[0], p[1]
        if msg == 0x20A: x += int(os.environ.get('SWGBM_AWAY', '-8000'))       # the wheel: on the screen, not in the window
        own = 0x8000 if WINE and w == cls.main() else 0          # agent.cpp leaves out the real pointer's
        cls.post(w, msg, cls.held | own | data << 16, (y & 0xFFFF) << 16 | x & 0xFFFF)

    @classmethod
    def key(cls, vk, up):
        cls.memory[36 + vk] = 0 if up else 0x80
        focus = struct.unpack_from('<I', cls.memory, 320)[0]
        if not user.IsWindow(C.c_void_p(focus)): focus = cls.main()
        if not focus: return
        alt = cls.memory[36 + 0x12] >> 7
        lp = 1 | user.MapVirtualKeyW(vk, 0) << 16 | (vk in (0x25, 0x26, 0x27, 0x28)) << 24 | alt << 29 | (0xC0000000 if up else 0)
        cls.post(focus, (0x104 if alt or vk in (0x79, 0x12) else 0x100) + up, vk, lp)

    @classmethod
    def picture(cls, x, y, w, h):
        """from inside the game, with Direct3D 11 only: Windows' own picture of a window
        nobody sees may be an old one. Black until the game shows its first."""
        if struct.unpack_from('<2i', cls.memory, 308) != (SW, SH): return Image(w, h, bytes(w * h * 4))
        struct.pack_into('<4i', cls.memory, 292, x, y, w, h)
        kernel.SetEvent(cls.ask)
        if kernel.WaitForSingleObject(cls.done, 3000) or not cls.memory[316]: raise RuntimeError('no picture from the game')
        return Image(w, h, cls.pixels[:w * h * 4])


def move(x, y):
    if BACKGROUND:
        Agent.at = int(x), int(y)
        if Agent.pid: Agent.mouse(0x200)
        return
    user.SetCursorPos(int(x), int(y))


def _button(flag, data=0):
    if BACKGROUND:
        if flag == 0x800: return Agent.mouse(0x20A, data & 0xFFFF)
        Agent.held = {2: Agent.held | 1, 4: Agent.held & ~1, 8: Agent.held | 2, 16: Agent.held & ~2}[flag]
        return Agent.mouse({2: 0x201, 4: 0x202, 8: 0x204, 16: 0x205}[flag])
    i = _Input(type=0)
    i.u.m = _Mouse(0, 0, data, flag, 0, None)
    _send(i)


def click(x, y):
    move(x, y); time.sleep(.12); _button(2); time.sleep(.06); _button(4); time.sleep(.12)


def wheel(n):
    _button(0x800, 120 * n)


def key(vk, down=None):
    for up in ((False, True) if down is None else (not down,)):
        if BACKGROUND: Agent.key(vk, up); time.sleep(.04); continue
        i = _Input(type=1)
        i.u.k = _Key(vk, user.MapVirtualKeyW(vk, 0), (2 if up else 0) | (1 if vk in (0x25, 0x26, 0x27, 0x28) else 0), 0, None)
        _send(i); time.sleep(.04)


def typing(seconds=4):
    """waits until a line to type in has the focus (known only of a game in the background)"""
    end = time.time() + seconds
    while BACKGROUND and time.time() < end:
        focus = struct.unpack_from('<I', Agent.memory, 320)[0]
        if focus and focus != Agent.main() and user.IsWindow(C.c_void_p(focus)): return True
        time.sleep(.05)
    return not BACKGROUND


def text(s, exact=False):
    # The letters themselves, not keys: the user's keyboard may be set to another alphabet, and
    # Wine on X11 makes no letters of posted keys (real ones are fine)
    line = struct.unpack_from('<I', Agent.memory, 320)[0] if BACKGROUND else 0
    for c in s if exact else s.upper():                  # exact: also the capitals, only on a hidden desktop
        if line and line != Agent.main(): Agent.post(line, 0x102, ord(c if exact else c.lower()), 1); time.sleep(.04)
        else: key(ord(c))


class Image:
    """Screen pixels, 4 bytes each (BGRA)."""
    def __init__(self, w, h, data):
        self.w, self.h, self.data = w, h, data

    def at(self, x, y):
        o = (y * self.w + x) * 4
        return self.data[o + 2], self.data[o + 1], self.data[o]

    def crop(self, x, y, w, h):
        return Image(w, h, b''.join(self.data[((y + r) * self.w + x) * 4:((y + r) * self.w + x + w) * 4] for r in range(h)))

    def save(self, name):
        rows = bytearray()
        for y in range(self.h):
            r = self.data[y * self.w * 4:(y + 1) * self.w * 4]
            o = bytearray(self.w * 3)
            o[0::3], o[1::3], o[2::3] = r[2::4], r[1::4], r[0::4]
            rows += b'\0' + o
        def chunk(t, d):
            return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
        path = os.path.join(OUT, name)
        open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', self.w, self.h, 8, 2, 0, 0, 0)) +
                               chunk(b'IDAT', zlib.compress(bytes(rows), 1)) + chunk(b'IEND', b''))
        return path


def grab(x=0, y=0, w=None, h=None):
    w, h = w or SW, h or SH
    if BACKGROUND:
        return Agent.picture(x, y, w, h)
    if WINE: return Image(w, h, bytes(w * h * 4))
    screen = C.c_void_p(user.GetDC(None))
    p = _bitmap(w, h, lambda dc: gdi.BitBlt(dc, 0, 0, w, h, screen, x, y, 0x00CC0020))
    user.ReleaseDC(None, screen)
    return p


def _bitmap(w, h, draw):
    """a picture that draw(device context) fills"""
    screen = user.GetDC(None); dc = C.c_void_p(gdi.CreateCompatibleDC(C.c_void_p(screen)))
    info = struct.pack('<IiiHHIIiiII', 40, w, -h, 1, 32, 0, 0, 0, 0, 0, 0)
    bits = C.c_void_p()
    bmp = C.c_void_p(gdi.CreateDIBSection(dc, info, 0, C.byref(bits), None, 0))
    old = C.c_void_p(gdi.SelectObject(dc, bmp))
    draw(dc)
    gdi.GdiFlush()
    data = C.string_at(bits, w * h * 4)
    gdi.SelectObject(dc, old); gdi.DeleteObject(bmp); gdi.DeleteDC(dc); user.ReleaseDC(None, C.c_void_p(screen))
    return Image(w, h, data)


def standin(source, target):
    """a program like Steam's: the code is scrambled in the file, and a last section restores it when it starts"""
    b = bytearray(open(source, 'rb').read())
    u = lambda at: struct.unpack_from('<I', b, at)[0]
    pe = u(60); n, = struct.unpack_from('<H', b, pe + 6); table = pe + 24 + struct.unpack_from('<H', b, pe + 20)[0]
    size, rva, raw, at = min(u(table + 8), u(table + 16)), u(table + 12), u(table + 16), u(table + 20)
    entry, base, end = u(pe + 40), u(pe + 52), u(pe + 80)
    lock = b.find(b'\x3D\xB7\0\0\0\x0F\x85')                 # may run beside other tests' games, see agent.cpp
    b[lock + 5:lock + 7] = b'\x90\xE9'
    b[at:at + size] = b[at:at + size].translate(bytes(x ^ 0x5A for x in range(256)))
    struct.pack_into('<I', b, table + 36, 0xE0000020)
    # pushad; mov esi,code; mov ecx,size; next: xor byte [esi],5Ah; inc esi; dec ecx; jnz next; popad; jmp entry
    code = b'\x60\xBE' + struct.pack('<I', base + rva) + b'\xB9' + struct.pack('<I', size) + b'\x80\x36\x5A\x46\x49\x75\xF9\x61\xE9'
    code += struct.pack('<i', entry - (end + len(code) + 4))
    b += b'\0' * (-len(b) % 4096)
    head = table + 40 * n
    b[head:head + 40] = b'.bind\0\0\0' + struct.pack('<IIII', 4096, end, 4096, len(b)) + b'\0' * 12 + struct.pack('<I', 0xE0000020)
    b += code.ljust(4096, b'\0')
    struct.pack_into('<H', b, pe + 6, n + 1); struct.pack_into('<I', b, pe + 40, end); struct.pack_into('<I', b, pe + 80, end + 4096)
    open(target, 'wb').write(b)


def put(source, name):
    """a file into the game folder. Not written in place: the workers' files can be links to those of the test copy"""
    target = os.path.join(GAME, name); shutil.copy2(source, target + '.new'); os.replace(target + '.new', target)


def launcher(*args):
    import userdotnet
    built = ['--no-build'] if os.environ.get('SWGB_BUILT') else []
    r = subprocess.run(['dotnet', 'run', *built, '--project', os.path.join(ROOT, 'tools', 'test', 'mods'), '--', *args], capture_output=True, text=True, errors='replace')
    if r.returncode: raise RuntimeError(r.stdout + r.stderr)
    return r.stdout.strip()


def launched(exe, *more):
    """what the launcher would start instead of a program"""
    return os.path.basename(launcher('program', os.path.abspath(os.path.join(GAME, exe)), *more).splitlines()[-1])


STEAM = os.path.join(ROOT, '..', 'swgb-versions', 'steam', 'Game')
OLD_MUSIC = os.path.join(ROOT, '..', 'swgb-versions', 'gog-old', 'Game', 'win32.dll')


def as_version(exe):
    """SWGB_VERSION=steam, gog-old or steam-real (run.py --version): the program that version starts instead; for Expanding Fronts the same"""
    version = os.environ.get('SWGB_VERSION')
    if not version or exe not in ('battlegrounds_x1.exe', 'Battlegrounds.exe'): return exe
    if '_test_slots' not in os.path.abspath(GAME): raise RuntimeError('only in the folders of the workers')
    made = exe[:-4] + ('.steam.exe' if version == 'steam' else '.swgbm.exe')
    if version == 'steam-real': os.environ.update(SteamAppId='356500', SteamGameId='356500')      # as the launcher does
    if not os.path.exists(os.path.join(GAME, made)):
        if version == 'steam': standin(os.path.join(GAME, exe), os.path.join(GAME, made))
        elif version == 'gog-old':
            put(OLD_MUSIC, 'win32.dll')
            return launched(exe)
        elif version == 'steam-real': shutil.copy(os.path.join(STEAM, exe), os.path.join(GAME, made))
        else: raise ValueError(version)
    return made


def copies(top, ef=False):
    """makes light copies of the test games in the folder top: Game and, if asked for, EF. Big files are
    links to the test copies', which nothing writes to; the rest are copies. Under Wine there is one
    game folder (wine.sh), of Expanding Fronts or not"""
    top = os.path.abspath(top); mark = os.path.join(top, 'made by run.py')
    if os.path.exists(top):
        if not os.path.exists(mark): sys.exit(top + ' is not mine: move it away')
        shutil.rmtree(top)
    os.makedirs(top); open(mark, 'w').close()
    folders = [('Game', os.path.join(ROOT, '..', 'Game')), ('EF', os.path.join(ROOT, '..', '_test_ef', 'Game'))][:2 if ef else 1]
    if WINE: folders = [('EF' if ef else 'Game', GAME)]
    for name, folder in folders:
        for d, _, files in os.walk(folder):
            to = os.path.join(top, name, os.path.relpath(d, folder)); os.makedirs(to, exist_ok=True)
            for f in files:
                a, b = os.path.join(d, f), os.path.join(to, f)
                # Expanding Fronts makes wide*.drs anew at every start
                if os.path.getsize(a) > 1 << 20 and not f.lower().startswith(('wide', 'swgbm')):
                    try: os.link(a, b); continue
                    except OSError:
                        if not WINE: raise                      # there: on another file system
                shutil.copy2(a, b)
    return top


def running():
    if BESIDE: return False
    out = subprocess.run(['tasklist', '/fo', 'csv', '/nh'], capture_output=True, text=True, errors='replace').stdout.lower()
    return 'battlegrounds' in out


def ini_with(text_, settings):
    """settings: {'Section.Key': value}"""
    for k, v in settings.items():
        sec, name = k.split('.')
        m = re.search(r'(?ms)^\[%s\]\s*$(.*?)(?=^\[|\Z)' % sec, text_)
        if not m:
            text_ = text_.rstrip() + '\n\n[%s]\n%s=%s\n' % (sec, name, v)
            continue
        body = m.group(1)
        new, n = re.subn(r'(?m)^%s=[^\n]*' % name, lambda _: '%s=%s' % (name, v), body, count=1)
        if not n:
            new = '\n%s=%s' % (name, v) + body
        text_ = text_[:m.start(1)] + new + text_[m.end(1):]
    return text_


def program():
    """takes the game program (*.exe) out of the test's arguments"""
    exe = next((a for a in sys.argv[1:] if a.lower().endswith('.exe')), None)
    if exe: sys.argv.remove(exe)
    return exe or 'battlegrounds_x1.exe'


class EfRegistry:
    """Expanding Fronts' settings for a test. EF has one set for every copy on the
    PC, so the player's own are put back afterwards; should a test be killed, the
    next one does it from the file."""
    KEY = r'Software\LucasArts Entertainment Company LLC\Star Wars Galactic Battlegrounds: Expanding Fronts'
    KEPT = os.path.join(OUT, 'ef_settings.json')
    # the game's size is this mod's; nothing that clashes with it
    TEST = {'Resolution Patch Enabled': 0, 'Window Mode': 0, 'Alternative Text Rendering': 0, 'Enable FPS': 1,
            'Auto Screen Size': 0, 'Screen Size X': 1366, 'Screen Size Y': 768}      # EF's own size, where a test uses it
    if BESIDE: TEST.update({'Ask At Startup': 0, 'Launch Version': 1})       # no window that asks which game

    @classmethod
    def read(cls, sub):
        out = {}
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, cls.KEY + '\\' + sub) as k:
                for i in range(winreg.QueryInfoKey(k)[1]):
                    name, value, kind = winreg.EnumValue(k, i); out[name] = [value, kind]
        except FileNotFoundError: pass
        return out

    @classmethod
    def write(cls, sub, values):
        now = cls.read(sub)
        with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER, cls.KEY + '\\' + sub, 0, winreg.KEY_ALL_ACCESS) as k:
            for name in now.keys() - values.keys(): winreg.DeleteValue(k, name)
            for name, (value, kind) in values.items(): winreg.SetValueEx(k, name, 0, kind, value)

    @classmethod
    def set(cls, values):
        if not os.path.exists(cls.KEPT):
            old = {sub: cls.read(sub) for sub in ('1.0', 'Configurator')}
            with open(cls.KEPT, 'w') as f: json.dump(old, f)
        cls.write('Configurator', dict(cls.read('Configurator'), **{n: [v, winreg.REG_DWORD] for n, v in dict(cls.TEST, **values).items()}))

    @classmethod
    def restore(cls):
        if not os.path.exists(cls.KEPT): return
        with open(cls.KEPT) as f: old = json.load(f)
        for sub, values in old.items(): cls.write(sub, values)
        os.remove(cls.KEPT)


class Session:
    DEFAULTS = {'Display.GameWidth': 1920, 'Display.GameHeight': 1080, 'Display.Renderer': 'auto', 'Display.Filter': 'nearest',
                'Display.Mode': 'borderless', 'Display.ScaleMode': 'aspect', 'Display.VSync': 1, 'Fixes.GameFPS': 60,
                'Enhancements.HDText': 0, 'Enhancements.SmoothFog': 0, 'Zoom.Enabled': 0, 'Video.PlayIntro': 0, 'Debug.Log': 1, 'Debug.Diagnostics': 0}

    FILES = ('ddraw.dll', 'dsound.dll', 'SWGBModern.ini', 'camera.csv', 'shown.csv', 'ddraw.ini', 'SWGBModern.start')

    def __init__(self, exe='battlegrounds_x1.exe', dlls=None, wrapper=None, wrapper_ini=None, ef=None, **settings):
        self.ef = ef or {}                      # Expanding Fronts: settings of its Configurator to change
        self.wrapper_ini = wrapper_ini or {}    # its settings to change (first occurrence: the general section)
        self.wrapper = wrapper                  # folder of another ddraw.dll + ddraw.ini to run instead of the mod
        self.dlls = dlls or os.path.join(ROOT, 'build', 'out')
        self.settings = dict(self.DEFAULTS, **{k.replace('__', '.'): v for k, v in settings.items()})
        if BACKGROUND: self.settings['Audio.Volume'] = 0
        self.exe = exe
        self.gw, self.gh = int(self.settings['Display.GameWidth']), int(self.settings['Display.GameHeight'])

    def __enter__(self):
        if running():
            sys.exit('a game is running: close it first')
        self.keep = tempfile.mkdtemp(prefix='swgbm-keep-')
        for f in self.FILES:
            if os.path.exists(os.path.join(GAME, f)):
                shutil.copy2(os.path.join(GAME, f), self.keep)
        try:
            self.ef_set = 'x2' in self.exe and not os.environ.get('SWGB_EF_HELD')      # else run.py did
            if self.ef_set: EfRegistry.set(self.ef)
            for f in self.FILES:
                if os.path.exists(os.path.join(GAME, f)): os.remove(os.path.join(GAME, f))
            for f in ('ddraw.dll', 'ddraw.ini') if self.wrapper else ('ddraw.dll', 'dsound.dll'):
                shutil.copy2(os.path.join(self.wrapper or self.dlls, f), GAME)
            if self.wrapper and self.wrapper_ini:
                ini = os.path.join(GAME, 'ddraw.ini')
                text = open(ini, encoding='latin-1').read()
                for k, v in self.wrapper_ini.items():
                    text, n = re.subn(r'(?m)^%s=.*$' % k, '%s=%s' % (k, v), text, count=1)
                    if not n: raise ValueError('no %s in ddraw.ini' % k)
                open(ini, 'w', encoding='latin-1').write(text)
            if not self.wrapper:
                base = open(os.path.join(ROOT, 'config', 'SWGBModern.ini')).read()
                open(os.path.join(GAME, 'SWGBModern.ini'), 'w').write(ini_with(base, self.settings))
            no_log()                                        # not the last run's
            move(SW // 2, SH - 4)
            self.start()
            if 'x2' in self.exe and not BESIDE: self.choose_ef()
            if self.wrapper and not BACKGROUND: self.to_front()
            self.wait_log('Renderer: using', 15)
            self.settle(6)
            left = None if self.wrapper else re.search('LEFT OUT.*', self.log())       # whatever is tested, the engine's changes fit
            if left: raise RuntimeError(left[0])
        except BaseException:
            self.__exit__(None, None, None)
            raise
        return self

    def __exit__(self, *exc):
        if getattr(self, 'p', None):
            if self.p.poll() is None:
                self.p.kill()
            self.p.wait()
        time.sleep(.3)
        self.keep_crash()
        if getattr(self, 'ef_set', False): EfRegistry.restore()       # only its own: other tests may be using them
        for f in self.FILES:
            kept, there = os.path.join(self.keep, f), os.path.join(GAME, f)
            end = time.time() + 10
            while True:                                               # after a crash under Wine, the files stay open for a while
                try:
                    if os.path.exists(kept): shutil.copy2(kept, there)
                    elif os.path.exists(there): os.remove(there)
                    break
                except PermissionError:
                    if time.time() > end: raise
                    time.sleep(.2)
        shutil.rmtree(self.keep)

    def keep_crash(self):
        """the log and the dump of a crash go to build/crashes: the next test makes the game's folder anew"""
        try:
            if self.wrapper or 'CRASH' not in self.log(): return
            to = os.path.join(ROOT, 'build', 'crashes', time.strftime('%m-%d %H.%M.%S ') + os.path.basename(sys.argv[0]) + ' %d' % self.p.pid); logs = os.path.dirname(logged('SWGBModern.log'))
            os.makedirs(to, exist_ok=True); shutil.copy2(os.path.join(logs, 'SWGBModern.log'), to)
            shutil.copytree(os.path.join(logs, 'crash dumps'), to, dirs_exist_ok=True)
            if os.path.exists(map_ := os.path.join(self.dlls, 'ddraw.map')): shutil.copy2(map_, to)      # the kit for other PCs has none
            print('  the crash is kept in ' + to, file=sys.stderr)
        except (OSError, AttributeError) as e: print('  the crash could not be kept: %s' % e, file=sys.stderr)

    def start(self):
        program_ = os.path.join(GAME, as_version(self.exe))
        self.p = Agent(program_) if BESIDE and (BACKGROUND or not self.wrapper) else subprocess.Popen([program_, 'NOSTARTUP'], cwd=GAME)
        globals()['_game'] = self.p.pid

    def choose_ef(self):
        """Expanding Fronts asks first which game to run: its own window, Launch"""
        user.FindWindowW.restype = user.GetDlgItem.restype = user.FindWindowExW.restype = C.c_void_p
        end = time.time() + 25
        while time.time() < end:
            w = user.FindWindowW(None, 'Select Game Version'); pid = C.c_ulong()
            if w: user.GetWindowThreadProcessId(C.c_void_p(w), C.byref(pid))
            if pid.value == self.p.pid:
                b = next((b for t in ('Launch', '&Launch') if (b := user.FindWindowExW(C.c_void_p(w), None, None, t))), None)
                if b: time.sleep(.3); user.PostMessageW(C.c_void_p(b), 0xF5, 0, 0); return
            time.sleep(.1)

    def to_front(self):
        """the game's own window, for a wrapper that leaves it behind others"""
        found, end = [], time.time() + 15
        @C.WINFUNCTYPE(C.c_int, C.c_void_p, C.c_void_p)
        def look(w, _):
            pid = C.c_ulong(); user.GetWindowThreadProcessId(C.c_void_p(w), C.byref(pid))
            if pid.value == self.p.pid and user.IsWindowVisible(C.c_void_p(w)): found.append(w)
            return 1
        while time.time() < end and not found:
            user.EnumWindows(look, None); time.sleep(.2)
        if not found: raise RuntimeError('the game shows no window')
        time.sleep(1.5)
        user.ShowWindow(C.c_void_p(found[0]), 6); user.ShowWindow(C.c_void_p(found[0]), 9)      # minimize, restore: to the front
        user.SetForegroundWindow(C.c_void_p(found[0]))

    def log(self):
        return open(logged('SWGBModern.log'), errors='replace').read()

    def wait_log(self, pattern, seconds):
        if self.wrapper:                        # writes no log: long enough for any step
            time.sleep(min(seconds, 7)); return True
        end = time.time() + seconds
        while time.time() < end:
            if self.p.poll() is not None:
                raise RuntimeError('the game ended during start')
            try:
                if re.search(pattern, self.log()):
                    return True
            except OSError:
                pass
            time.sleep(.1)
        return False

    def settle(self, limit=5, quiet=.6):
        """waits until the picture stops changing"""
        if WINE and not BACKGROUND: time.sleep(min(limit, 2.5)); return
        last, since, end = None, time.time(), time.time() + limit
        while time.time() < end:
            now = zlib.crc32(grab(SW // 4, SH // 4, SW // 2, SH // 2).data)
            if now != last:
                last, since = now, time.time()
            elif time.time() - since > quiet:
                return
            time.sleep(.08)

    def alive(self):
        return self.p.poll() is None and 'CRASH' not in self.log()

    def used(self):
        """processor time of the game so far, in seconds"""
        t = [C.c_ulonglong() for _ in range(4)]
        kernel.GetProcessTimes(C.c_void_p(int(self.p._handle)), *map(C.byref, t)); return (t[2].value + t[3].value) / 1e7

    # positions: menu = the 800x600 screens, game = pixels of the running game
    def menu(self, x, y):
        s = min(SW / 800, SH / 600)
        click((SW - 800 * s) / 2 + x * s, (SH - 600 * s) / 2 + y * s)

    def game(self, x, y):
        s = min(SW / self.gw, SH / self.gh)
        return (SW - self.gw * s) / 2 + x * s, (SH - self.gh * s) / 2 + y * s

    def pause_menu(self, entry):
        """clicks an entry of the game menu (F10), which Expanding Fronts places elsewhere"""
        ef = 'x2' in self.exe
        x, y = {'quit': (1936, 803) if ef else (1936, 836), 'restart': (1936, 1015) if ef else (1936, 1048)}[entry]
        click(x * SW / 3840, y * SH / 2160)

    def screen(self, name, limit=5):
        """waits until the game shows this screen (from the mod's log); False: it never came"""
        if self.wrapper: self.settle(min(limit, 3), .4); return True
        end = time.time() + limit
        while time.time() < end:
            seen = re.findall(r'screen: (.*)', self.log())
            if seen and seen[-1].strip() == name: time.sleep(.15); return True     # it still has to be drawn
            time.sleep(.03)
        return False

    def player(self):
        """Single Player, creating the test player when asked for one"""
        self.menu(364, 214)
        if self.screen('Main Menu / PlayerName Dialog', .8) or self.wrapper:
            self.menu(422, 299); text('TEST'); self.menu(324, 353); self.screen('Main Menu', 2)
            self.menu(364, 214)
        self.settle(2, .3)

    def campaign(self, objectives=False):
        """Episode I, Boss Nass, mission 1: always the same map. objectives: leave that window open"""
        for n in range(3):                                      # a click right after a menu appeared can be lost
            if n != 1: self.player()
            self.menu(600, 113)
            if self.screen('Campaign Game Screen'): break
        self.menu(271, 123); self.screen('Game Mission Dialog')
        self.menu(112, 140); self.screen('Game Mission Dialog / Scenario Difficulty Dialog')
        self.menu(318, 481)
        if self.wrapper: time.sleep(2.2)
        else: self.screen('Multimedia Screen', 8); time.sleep(.6)      # the briefing
        self.briefing = grab(); before = 0 if self.wrapper else self.log().count('screen: Game Screen')     # of earlier battles
        key(0x1B)
        if not self.wait_log(r'game (?!800x600)\d+x\d+ ->' if self.wrapper else r'(?s)\A(?>.*?screen: Game Screen){%d}' % (before + 1), 25):      # (?>: without going back, or the tenth battle takes hours
            grab().save('no_battle.png'); raise RuntimeError('no battle came: see no_battle.png')
        self.screen('Game Screen / Objective Dialog', 3)
        if not objectives: key(0x0D); self.screen('Game Screen', 3)    # Objectives: OK
        time.sleep(.5)
        return self


class Film:
    """Records small pictures of the screen with their times while the game is
    driven (with Film() as f: ...); f.shots = [(seconds, Image)], changed ones only."""
    def __init__(self, w=480, h=270):
        self.w, self.h, self.shots, self.end = w, h, [], False

    def small(self):
        screen = C.c_void_p(user.GetDC(None)); dc = C.c_void_p(gdi.CreateCompatibleDC(screen))
        info = struct.pack('<IiiHHIIiiII', 40, self.w, -self.h, 1, 32, 0, 0, 0, 0, 0, 0); bits = C.c_void_p()
        bmp = C.c_void_p(gdi.CreateDIBSection(dc, info, 0, C.byref(bits), None, 0)); old = C.c_void_p(gdi.SelectObject(dc, bmp))
        gdi.SetStretchBltMode(dc, 3)
        gdi.StretchBlt(dc, 0, 0, self.w, self.h, screen, 0, 0, SW, SH, 0x00CC0020); gdi.GdiFlush()
        data = C.string_at(bits, self.w * self.h * 4)
        gdi.SelectObject(dc, old); gdi.DeleteObject(bmp); gdi.DeleteDC(dc); user.ReleaseDC(None, screen)
        return Image(self.w, self.h, data)

    def run(self):
        while not self.end:
            p = self.small(); t = time.time() - self.t0
            if not self.shots or p.data != self.shots[-1][1].data: self.shots.append((t, p))
            time.sleep(.03)

    def __enter__(self):
        import threading
        self.t0 = time.time(); self.thread = threading.Thread(target=self.run); self.thread.start()
        return self

    def __exit__(self, *exc):
        self.end = True; self.thread.join()

    def sheet(self, name, a=0, b=1e9, cols=5):
        """the shots between a and b seconds, side by side; prints their times"""
        s = [x for x in self.shots if a <= x[0] <= b]
        rows = (len(s) + cols - 1) // cols; blank = bytes(self.w * 4)
        out = b''.join(b''.join(s[r * cols + c][1].data[y * self.w * 4:(y + 1) * self.w * 4] if r * cols + c < len(s) else blank for c in range(cols))
                       for r in range(rows) for y in range(self.h))
        print(name, [round(x[0], 2) for x in s])
        return Image(self.w * cols, self.h * rows, out).save(name)
