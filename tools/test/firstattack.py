"""Expanding Fronts: may this unit attack that one? The first answer after the start of the
program has to be the same as all later ones. It was often wrong, which made players lose
sync in network games (ApplyFirstAttack in src/ddraw/patches.cpp). What the fault answers
depends on what reading the file leaves behind, so every kind of unit asks about every other.
usage: firstattack.py battlegrounds_x2.exe [folder with another build's DLLs]"""
import sys
from gamelib import *
from netstate import Net, kernel as k

exe = program()
LOADED = 0x7B1800                               # 1 once EF has read its list of units

with Session(exe=exe, dlls=sys.argv[1] if len(sys.argv) > 1 else None) as s:
    s.campaign(); n = Net(s.p._handle)
    k.VirtualAllocEx.restype = k.CreateRemoteThread.restype = C.c_void_p
    page = k.VirtualAllocEx(C.c_void_p(n.h), None, 0x1000, 0x3000, 0x40)

    def ask(units, target, forget):
        """calls the game's own check in the game: the answer to each of the units"""
        code = b''
        for i, unit in enumerate(units):
            if forget: code += struct.pack('<HII', 0x05C7, LOADED, 0)                          # mov [LOADED],0
            code += struct.pack('<BIBI', 0x68, target, 0xB9, n.u(unit + 0x7C))                 # push target; mov ecx,the unit's mind
            code += struct.pack('<BIHB', 0xB8, 0x41C530, 0xD0FF, 0xA3) + struct.pack('<I', page + 0xC00 + 4 * i)       # mov eax,the check; call eax; mov [answer],eax
        n.write(page, code + b'\xC2\x04\x00')
        thread = C.c_void_p(k.CreateRemoteThread(C.c_void_p(n.h), None, 0, C.c_void_p(page), None, 0, None))
        if k.WaitForSingleObject(thread, 5000): raise RuntimeError('no answer')
        return struct.unpack('<%dI' % len(units), n.read(page + 0xC00, 4 * len(units)))

    world = n.u(n.u(n.at) + 0x420); kinds = {}        # one unit of each type of each player, animals too
    for i in range(struct.unpack('<H', n.read(world + 0x48, 2))[0]):
        units = n.u(n.u(n.u(world + 0x4C) + 4 * i) + 0x78)
        for j in range(n.u(units + 8)):
            unit = n.u(n.u(units + 4) + 4 * j)
            if unit and n.read(n.u(unit + 0x14) + 4, 1) == b'\x46' and n.u(unit + 0x7C): kinds.setdefault((i, n.u(unit + 0x14)), unit)
    asked = yes = wrong = 0
    for (owner, _), target in kinds.items():
        units = [u for (i, _), u in kinds.items() if i != owner]
        if not units: continue
        first, later = ask(units, target, True), ask(units, target, False)
        asked += len(first); yes += sum(later); wrong += sum(a != b for a, b in zip(first, later))
    print('asked %d times, %d times "yes", %d first answers were wrong' % (asked, yes, wrong))
    if not s.alive(): sys.exit('the game closed')
if not yes or wrong: sys.exit(1)
