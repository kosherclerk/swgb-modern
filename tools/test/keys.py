"""Arrow keys: the camera must stand still when none is held. Windows only defines
two bits of each key's state; the engine takes any other bit for a held key, and
then the map scrolls by itself. Those bits are set here inside the running game.
Also: an arrow held while switching to another program and released there.
usage: keys.py [exe] [folder with the dlls]"""
import struct
import sys
import tkinter
from gamelib import *

exe = next((a for a in sys.argv[1:] if a.lower().endswith('.exe')), 'battlegrounds_x1.exe')
dlls = next((a for a in sys.argv[1:] if not a.lower().endswith('.exe')), None)
k32 = C.WinDLL('kernel32', use_last_error=True)
for f in ('OpenProcess', 'VirtualAllocEx'): getattr(k32, f).restype = C.c_void_p
bad = []


def check(what, ok):
    print(('ok    ' if ok else 'WRONG ') + what, flush=True)
    if not ok: bad.append(what)


def view():
    """where the camera is (the DLL writes it at every picture)"""
    return tuple(open(os.path.join(GAME, 'camera.csv')).read().strip().split('\n')[-1].split(',')[1:3])


def still(seconds=1.2):
    time.sleep(.3); a = view(); time.sleep(seconds); return a == view()


def moves(k):
    a = view(); key(k, True); time.sleep(.5); key(k, False); time.sleep(.3); return a != view()


class Noise:
    """sets an undefined bit in every key state the game asks for"""
    def __init__(self, pid):
        self.h = C.c_void_p(k32.OpenProcess(0x1F0FFF, False, pid))
        self.at = self.export()
        old = self.read(self.at, 6)
        # Windows: jmp [..]. Wine: mov edi,edi; push ebp; mov ebp,esp; pop ebp, and then it goes on behind them.
        if old[:2] != b'\xff\x25' and old != b'\x8b\xff\x55\x8b\xec\x5d': raise RuntimeError('GetKeyboardState starts with ' + old.hex())
        m = k32.VirtualAllocEx(self.h, None, 4096, 0x3000, 0x40)
        # push [esp+4]; call original; pushad; mov ecx,256; mov edx,[esp+36]; or byte [edx+ecx-1],2; loop; popad; ret 4
        code = b'\xff\x74\x24\x04\xe8\x19\x00\x00\x00\x60\xb9\x00\x01\x00\x00\x8b\x54\x24\x24\x80\x4c\x0a\xff\x02\xe2\xf9\x61\xc2\x04\x00'
        code += b'\x90' * (34 - len(code)) + old + b'\xe9' + struct.pack('<i', self.at + 6 - (m + 34 + 6 + 5))
        self.write(m, code); self.write(self.at, b'\xe9' + struct.pack('<i', m - self.at - 5) + b'\x90')

    def read(self, a, n):
        b = C.create_string_buffer(n)
        if not k32.ReadProcessMemory(self.h, C.c_void_p(a), b, n, None): raise C.WinError(C.get_last_error())
        return b.raw

    def write(self, a, d):
        o = C.c_ulong()
        if not k32.VirtualProtectEx(self.h, C.c_void_p(a), len(d), 0x40, C.byref(o)) or not k32.WriteProcessMemory(self.h, C.c_void_p(a), d, len(d), None): raise C.WinError(C.get_last_error())
        k32.FlushInstructionCache(self.h, C.c_void_p(a), len(d))

    def export(self):
        """GetKeyboardState in the game's 32-bit user32.dll"""
        mods, need = (C.c_void_p * 512)(), C.c_ulong()
        k32.K32EnumProcessModulesEx(self.h, mods, C.sizeof(mods), C.byref(need), 1)
        for b in filter(None, mods):
            name = C.create_unicode_buffer(260); k32.K32GetModuleBaseNameW(self.h, C.c_void_p(b), name, 260)
            if name.value.lower() != 'user32.dll': continue
            u32 = lambda a, n=1: struct.unpack('<%dI' % n, self.read(b + a, 4 * n))
            d = u32(u32(u32(0x3c)[0] + 0x78)[0] + 20, 5)      # functions, names, tables
            for i, n in enumerate(u32(d[3], d[1])):
                if self.read(b + n, 17) == b'GetKeyboardState\0':
                    return b + u32(d[2] + 4 * struct.unpack('<H', self.read(b + d[4] + 2 * i, 2))[0])[0]
        raise RuntimeError('GetKeyboardState not found')


with Session(exe=exe, dlls=dlls, Debug__CameraTrace=1, Fixes__PauseOnFocusLoss=0) as s:
    s.campaign(); move(SW // 2, SH // 2 - 200)
    check('no key: the camera stands still', still())
    check('an arrow key moves it', moves(0x27) and moves(0x25))
    t = tkinter.Tk(); t.geometry('500x300+100+100'); t.update()
    key(0x27, True); time.sleep(.4)
    t.focus_force(); t.update(); time.sleep(.5); key(0x27, False); t.update(); time.sleep(.2)
    t.destroy(); time.sleep(.3); click(SW // 2, SH // 5); time.sleep(.3)
    check('an arrow released in another program is not held any more', still())
    Noise(s.p.pid)
    check('undefined key bits: the camera stands still', still())
    check('... and an arrow key still moves it', moves(0x27) and moves(0x25))
    check('the game runs', s.alive())
sys.exit(1 if bad else 0)
