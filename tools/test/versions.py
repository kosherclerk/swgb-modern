"""The other versions of the game. All have the same data and the same code as GOG's
current one, which the other tests use.
- GOG's version of 2014: its win32.dll keeps Clone Campaigns from starting. The launcher
  starts a copy of the program that loads a corrected file; win32.dll stays as it is.
  Needs that file in ../swgb-versions/gog-old/Game.
- Steam: the code is encrypted in the file. Here a stand-in made from GOG's programs:
  scrambled, and restored by a last section when it starts. (The real ones need Steam.)
usage: versions.py [gog] [steam]"""
import os
import struct
import subprocess
import sys
os.environ.setdefault('SWGB_BESIDE', '1')
from gamelib import *

parts = [a for a in sys.argv[1:] if a in ('gog', 'steam')] or ['gog', 'steam']
bad = []


def check(what, ok):
    print(('ok    ' if ok else 'WRONG ') + what, flush=True)
    if not ok: bad.append(what)


def standin(source, target):
    b = bytearray(open(source, 'rb').read())
    u = lambda at: struct.unpack_from('<I', b, at)[0]
    pe = u(60); n, = struct.unpack_from('<H', b, pe + 6); table = pe + 24 + struct.unpack_from('<H', b, pe + 20)[0]
    size, rva, raw, at = min(u(table + 8), u(table + 16)), u(table + 12), u(table + 16), u(table + 20)
    entry, base, end = u(pe + 40), u(pe + 52), u(pe + 80)
    lock = b.find(b'\x3D\xB7\0\0\0\x0F\x85')                 # may run beside other tests' games, see agent.cpp
    b[lock + 5:lock + 7] = b'\x90\xE9'
    b[at:at + size] = bytes(x ^ 0x5A for x in b[at:at + size])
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


def program(exe, *more):
    """what the launcher would start"""
    r = subprocess.run(['dotnet', 'run', '--project', os.path.join(ROOT, 'tools', 'test', 'mods'), '--', 'program', os.path.abspath(os.path.join(GAME, exe)), *more], capture_output=True, text=True)
    if r.returncode: raise RuntimeError(r.stdout + r.stderr)
    return os.path.basename(r.stdout.strip().splitlines()[-1])


def play(name, exe, mm):
    with Session(exe=exe) as s:
        log = s.log()
        check(name + ': recognized', 'loaded into Unknown' not in log and re.search(r'widescreen: (\d+)/\1 immediate', log) is not None)
        check(name + ': sound separate from Windows', 'mixer functions redirected (%s)' % mm in log)
        s.campaign(); check(name + ': a mission runs', s.alive() and 'screen: Game Screen' in s.log())
        grab().save('version_%s.png' % name.replace(' ', '_'))


made = []
try:
    if 'gog' in parts:
        old = os.path.join(ROOT, '..', 'swgb-versions', 'gog-old', 'Game', 'win32.dll'); music = os.path.join(GAME, 'win32.dll')
        if not os.path.exists(old): check("GOG's old win32.dll is not here: not tested", False)
        else:
            kept, theirs = open(music, 'rb').read(), open(old, 'rb').read()
            try:
                open(music, 'wb').write(theirs)
                exe = program('battlegrounds_x1.exe'); made += [exe, 'swgbm.dll']
                check('old GOG: a copy is started', exe == 'battlegrounds_x1.swgbm.exe')
                play('old GOG', exe, 'SWGBM.dll')
                check('old GOG: win32.dll untouched', open(music, 'rb').read() == theirs)
            finally: open(music, 'wb').write(kept)
    if 'steam' in parts:
        for source, exe, mm in (('battlegrounds_x1.exe', 'steam_x1.exe', 'WIN32.dll'), ('Battlegrounds.exe', 'steam_base.exe', 'WINMM.dll')):
            standin(os.path.join(GAME, source), os.path.join(GAME, exe)); made.append(exe)
            copy = program(exe, '4gb')       # which Steam's do not take; made.append(copy)
            check('%s: a copy is started' % exe, copy == exe[:-4] + '.swgbm.exe')
            play('Steam ' + ('Clone Campaigns' if '_x1' in exe else 'base game'), copy, mm)
finally:
    for f in made:
        if os.path.exists(os.path.join(GAME, f)): os.remove(os.path.join(GAME, f))
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
