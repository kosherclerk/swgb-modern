"""Every renderer must show the same picture, and the game must quit cleanly.
For each renderer: the main menu (HD text on) in every filter, switched while
the game runs, compared pixel by pixel with the reference (Direct3D 11); windowed
mode and Alt+Enter; processor use in the menu; then Exit from the menu - the process must end by itself,
without a crash dump.   usage: renderers.py [folder with DLLs] [names...]"""
import ctypes as C
import ctypes.wintypes
import os
import pickle
import sys
import time

from gamelib import GAME, OUT, SH, SW, Session, grab, ini_with, key, move

args = sys.argv[1:]
dlls = args.pop(0) if args and os.path.isdir(args[0]) else None
names = args or ['d3d11', 'software', 'd3d10', 'd3d12', 'opengl', 'vulkan']
REF = os.path.join(OUT, 'reference.pickle')
failed = 0


def differ(a, b, limit):
    """part of the pixels that differ by more than limit (0-255), in %"""
    if a.data == b.data:
        return 0.0
    n = bad = 0
    for i in range(0, len(a.data), 4 * 13):          # every 13th pixel
        n += 1
        bad += max(abs(a.data[i] - b.data[i]), abs(a.data[i + 1] - b.data[i + 1]), abs(a.data[i + 2] - b.data[i + 2])) > limit
    return bad * 100.0 / n


def stranger(a, b, pid):
    """the other program whose window is where the two pictures differ, or None"""
    at = [i // 4 for i in range(0, len(a.data), 4 * 13) if a.data[i:i + 3] != b.data[i:i + 3]]
    i = at[len(at) // 2]
    u, k = C.windll.user32, C.windll.kernel32
    u.WindowFromPoint.argtypes, u.WindowFromPoint.restype, k.OpenProcess.restype = [C.wintypes.POINT], C.c_void_p, C.c_void_p
    owner, name, size = C.c_ulong(), C.create_unicode_buffer(600), C.c_ulong(600)
    u.GetWindowThreadProcessId(C.c_void_p(u.WindowFromPoint(C.wintypes.POINT(i % a.w, i // a.w))), C.byref(owner))
    if owner.value == pid: return None
    process = C.c_void_p(k.OpenProcess(0x1000, 0, owner.value))
    k.QueryFullProcessImageNameW(process, 0, name, C.byref(size)); k.CloseHandle(process)
    return os.path.basename(name.value) or 'another program'


def dumps():
    d = os.path.join(GAME, 'SWGBModern', 'logs', 'crash dumps')
    return set(os.listdir(d)) if os.path.isdir(d) else set()


def cpu(p):
    """processor seconds the game has used"""
    t = [C.c_ulonglong() for _ in range(4)]
    C.windll.kernel32.GetProcessTimes(C.c_void_p(int(p._handle)), *map(C.byref, t))
    return (t[2].value + t[3].value) / 1e7


def busy(p):
    global ok
    c, t = cpu(p), time.time(); time.sleep(2)
    share = (cpu(p) - c) / (time.time() - t) * 100
    notes.append('%.0f%% of a core' % share); ok &= share < 40


reference = pickle.load(open(REF, 'rb')) if os.path.exists(REF) and names[0] != 'd3d11' else {}
for name in names:
    before, notes, ok = dumps(), [], True
    # With Direct3D 12 and Vulkan a thread of AMD's 32-bit driver used a whole core
    # in the menu; not always with HD text on.
    with Session(dlls=dlls, Display__Renderer=name) as s:
        s.wait_log('screen: Main Menu', 10); s.settle(3); move(SW // 2, 20); time.sleep(2); busy(s.p)
    with Session(dlls=dlls, Display__Renderer=name, Display__Filter='nearest', Enhancements__HDText=1) as s:
        s.wait_log('screen: Main Menu', 10); s.settle(4)     # not an empty screen while starting
        used = [l for l in s.log().splitlines() if 'Renderer: using' in l][-1].split('using ')[1]
        ok &= 'fallback' not in used
        ini = os.path.join(GAME, 'SWGBModern.ini')
        for f in ('nearest', 'sharp', 'bilinear', 'bicubic', 'lanczos'):
            text = ini_with(open(ini).read(), {'Display.Filter': f})
            open(ini + '.new', 'w').write(text)
            for _ in range(20):                      # in one step: the game may be reading it
                try: os.replace(ini + '.new', ini); break
                except PermissionError: time.sleep(.05)
            time.sleep(1.6)
            pic = grab()
            if name == 'd3d11': reference[f] = (pic.w, pic.h, pic.data)
            elif f in reference:
                from gamelib import Image
                d = differ(pic, Image(*reference[f]), 2 if f != 'bilinear' else 12)
                notes.append('%s %.2f%%' % (f, d)); ok &= d < 0.3 or (name == 'software' and f in ('bicubic', 'lanczos'))   # which it replaces by Sharp
                if d >= 0.3: pic.save('%s_%s.png' % (name, f))
        for n in range(2):                           # windowed and back
            key(0x12, True); key(0x0D); key(0x12, False); time.sleep(1.3)
            if n == 0: windowed = grab().data != pic.data
        shot = grab(); back = differ(shot, pic, 12)
        if back >= 0.3:
            shot.save('%s_back.png' % name)
            over = stranger(shot, pic, s.p.pid)
            for _ in range(20 if over else 0):       # Windows shows notifications while the game is in a window: 5 s, 1.23% of a 4K screen
                time.sleep(.5); back = differ(grab(), pic, 12)
                if back < 0.3: break
            if over: notes.append('%s was over the game' % over)
        notes.append('windowed %s, back %.2f%%' % ('yes' if windowed else 'NO', back)); ok &= windowed and back < 0.3
        s.menu(54, 567)                              # Exit
        for _ in range(60):
            if s.p.poll() is not None: break
            time.sleep(.1)
        code, log = s.p.poll(), s.log()
        clean = code is not None and 'CRASH' not in log and 'present failed' not in log and dumps() == before
        notes.append('quit clean' if clean else 'QUIT: exit code %s%s' % (code, ', crashed' if 'CRASH' in log or dumps() != before else ''))
        ok &= clean
    failed += not ok
    print('%-5s %-9s [%s] %s' % ('ok' if ok else 'FAIL', name, used, ', '.join(notes)), flush=True)
if 'd3d11' in names: pickle.dump(reference, open(REF, 'wb'))
sys.exit(1 if failed else 0)
