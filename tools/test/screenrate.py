"""On Wayland the mod can't ask which monitor the game is on, and may start with the rate of
another one. Here it starts with a wrong rate on purpose (SWGBM_HZ) and has to measure the right one.
usage: screenrate.py [folder with another build's DLLs]"""
import sys
from gamelib import *

DLLS = sys.argv[1] if len(sys.argv) > 1 else None


class Mode(C.Structure):
    _fields_ = [('name', C.c_wchar * 32), ('a', C.c_ushort * 2), ('size', C.c_ushort), ('b', C.c_ushort), ('rest', C.c_ulong * 45)]


mode = Mode(size=220); user.EnumDisplaySettingsW(None, -1, C.byref(mode))
real = mode.rest[(184 - 72) // 4]            # dmDisplayFrequency
wrong = 100 if real != 100 else 75
os.environ['SWGBM_HZ'] = str(wrong)
ok = True
for renderer in ('auto', 'd3d12', 'vulkan', 'opengl'):
    with Session(dlls=DLLS, Display__Renderer=renderer) as s:
        s.wait_log('refresh rate: (not )?found', 9)
        name, limits = re.search('Renderer: using (.*)', s.log())[1], [int(n) for n in re.findall(r'frame limiter:? (\d+) fps', s.log())]
    good = limits[0] == wrong and limits[-1] == real; ok &= good
    print('%s %s: the limiter starts at %d and ends at %d, the monitor has %d Hz' % ('ok   ' if good else 'WRONG', name, limits[0], limits[-1], real), flush=True)
sys.exit(not ok)
