"""Runs the tests.   usage: run.py [quick|all]
  quick  without the game, about 20 s: text layer against known pictures, sprite reader, mod manager
  all    also in the real game (takes over mouse and screen, about 15 minutes)"""
import os
import subprocess
import sys
import time

here = os.path.dirname(os.path.abspath(__file__))
bash = r'C:\Program Files\Git\bin\bash.exe'
mode = sys.argv[1] if len(sys.argv) > 1 else 'quick'
script = lambda name, *a: [bash, os.path.join(here, name), *map(str, a)]
game = lambda name, *a: [sys.executable, os.path.join(here, name), *map(str, a)]
offline = [('text layer, screens like the game', script('textlayer.sh', 500, 2, 4, 6, 8)), ('text layer, overlapping texts', script('textlayer.sh', 500, 1, 3, 5, 7)),
           ('text layer, partly covered text', script('textlayer.sh', 'cut')),
           ('renderers left out after failures', script('guard.sh')),
           ('sprite reader with damaged data', script('slpfuzz.sh', 10)),
           ('mod manager', ['dotnet', 'run', '--project', os.path.join(here, 'mods')])]
ingame = [('random calls with sanitizers', script('sanitize.sh')), ('Vulkan validation', script('vkcheck.sh')), ('camera, fog pattern', game('camera.py', 0)), ('camera, smooth fog', game('camera.py', 1)), ('zoom', game('zoom.py', 0)), ('zoom with HD text', game('zoom.py', 1)),
          ('smooth fog while scrolling', game('fog.py')), ('HD text: databank, cards, scores', game('hdtext.py')), ('HD text: window while zooming', game('dialog.py')),
          ('technology tree', game('techtree.py', 0)), ('technology tree, HD text', game('techtree.py', 1)),
          ('arrow keys', game('keys.py')), ('arrow keys, base game', game('keys.py', 'Battlegrounds.exe')),
          ('focus and screens', game('screens.py')), ('focus and screens with zoom, base game', game('screens.py', 'Battlegrounds.exe', 1)),
          ('mouse lock', game('mouse.py')), ('mouse lock, base game, windowed', game('mouse.py', 'Battlegrounds.exe', 'windowed')),
          ('window, closing in the intro, odd settings', game('window.py')),
          ('menus without freezes', game('menus.py')), ('menus without freezes, base game', game('menus.py', 'Battlegrounds.exe')),
          ('driver that crashes at the start', game('safestart.py')),
          ('partial updates in every renderer', game('partial.py')),
          ('renderers and quitting', game('renderers.py'))]
failed = []


def report(name, code, text, t):
    print('%s  %s (%.0f s)' % ('ok  ' if code == 0 else 'FAIL', name, t), flush=True)
    if code:
        failed.append(name); print('      ' + text.strip().replace('\n', '\n      '), flush=True)


t0 = time.time()
runs = [(n, subprocess.Popen(c, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)) for n, c in offline]
for n, p in runs:
    out = p.communicate()[0]; report(n, p.returncode, out, time.time() - t0)
if mode == 'all':
    for n, c in ingame:
        t = time.time(); r = subprocess.run(c, capture_output=True, text=True); report(n, r.returncode, r.stdout + r.stderr, time.time() - t)
print('all ok' if not failed else 'FAILED: ' + ', '.join(failed))
sys.exit(1 if failed else 0)
