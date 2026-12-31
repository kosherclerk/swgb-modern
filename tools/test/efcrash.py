"""Expanding Fronts has a crash reporter of its own, for the game's main thread. A crash there is also in our log, with
the place, and EF's report is still written. A crash in any other thread is ours: log line and minidump.
usage: efcrash.py battlegrounds_x2.exe [folder with an older build's DLLs]"""
import glob
import sys
import tempfile
from gamelib import *

exe = program(); dlls = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else None
kernel = C.windll.kernel32; kernel.OpenProcess.restype = kernel.CreateRemoteThread.restype = C.c_void_p
kLoop = 0x425E93                                             # in the game's main loop
kNowhere = 0x1000                                            # never memory of a program
reports = os.path.join(tempfile.gettempdir(), 'battlegrounds_x2.exe_*'); bad = []


def crash(what, do, place):
    """The game's log line about it, and the new reports of EF."""
    before = set(glob.glob(reports))
    with Session(exe=exe, dlls=dlls) as s:
        s.keep_crash = lambda: None; s.settle(3, .5)
        dumps = os.path.join(GAME, 'SWGBModern', 'logs', 'crash dumps', '*.dmp'); had = set(glob.glob(dumps))
        h = C.c_void_p(kernel.OpenProcess(0x1F0FFF, False, s.p.pid)); ok = do(h); kernel.CloseHandle(h)
        if not ok: sys.exit('could not make the game crash')
        end = time.time() + 20
        while s.p.poll() is None and time.time() < end: time.sleep(.2)
        line = re.findall('CRASH: .*', s.log()); print(f'{what}:', '\n'.join(line) or 'no line in the log')
        if len(line) != 1 or '%08x' % place not in line[0].lower(): bad.append(f'{what}: the log does not name the place')
        if s.p.poll() is None: bad.append(f'{what}: the game still runs')
        ours = set(glob.glob(dumps)) - had
        for f in ours: os.remove(f)
    theirs = set(glob.glob(reports)) - before
    for f in theirs: print('EF wrote', os.path.basename(f), os.listdir(f)); shutil.rmtree(f)       # made by this test
    return len(ours), len(theirs)


ours, theirs = crash('main thread', lambda h: kernel.WriteProcessMemory(h, C.c_void_p(kLoop), bytes([0x0F, 0x0B]), 2, None), kLoop)   # ud2
if not theirs: bad.append("Expanding Fronts' report is missing")
if ours: bad.append('two reports of one crash')
ours, _ = crash('another thread', lambda h: kernel.CreateRemoteThread(h, None, 0, C.c_void_p(kNowhere), None, 0, None), kNowhere)
if ours != 1: bad.append('another thread: no minidump')
sys.exit('FAIL  ' + '; '.join(bad)) if bad else print('ok')
