"""Runs the tests.   usage: run.py [quick|all|changed|ef|failed|name...]
  quick    without the game, about 20 s: text layer against known pictures, sprite reader, mod manager
  all      also in the real game, and in Expanding Fronts (takes over mouse and screen, about 20 minutes)
  changed  quick, and the game tests for the files changed since the last commit
  ef       quick, and only Expanding Fronts in the real game (about 5 minutes)
  failed   those that failed last time
  name...  those with one of the words in their name or command: run.py fog tooltip
--list shows the choice without running it."""
import os
import re
import subprocess
import sys
import time

here = os.path.dirname(os.path.abspath(__file__))
bash = r'C:\Program Files\Git\bin\bash.exe'
args = [a for a in sys.argv[1:] if a != '--list'] or ['quick']
mode = args[0]
script = lambda name, *a: [bash, os.path.join(here, name), *map(str, a)]
game = lambda name, *a: [sys.executable, os.path.join(here, name), *map(str, a)]
offline = [('text layer, screens like the game', script('textlayer.sh', 500, 2, 4, 6, 8)), ('text layer, overlapping texts', script('textlayer.sh', 500, 1, 3, 5, 7)),
           ('text layer, partly covered text', script('textlayer.sh', 'cut')),
           ('renderers left out after failures', script('guard.sh')),
           ('sprite reader with damaged data', script('slpfuzz.sh', 10)),
           ('mod manager', ['dotnet', 'run', '--project', os.path.join(here, 'mods')])]
# no game either, but only when a part of the DLLs is tested: small windows, and all cores for half a minute
nogame = [('random calls with sanitizers', script('sanitize.sh')), ('Vulkan validation', script('vkcheck.sh'))]
ingame = [('camera, fog pattern', game('camera.py', 0)), ('camera, smooth fog', game('camera.py', 1)), ('zoom', game('zoom.py', 0)), ('zoom with HD text', game('zoom.py', 1)),
          ('smooth fog while scrolling', game('fog.py')), ('HD text: databank, cards, scores', game('hdtext.py')), ('zoom and menus', game('dialog.py')),
          ('tooltip while zoomed', game('tooltip.py')), ('tooltip while zoomed, base game', game('tooltip.py', 'Battlegrounds.exe', 0)),
          ('technology tree, 1440 lines', game('techtree.py', 1, 1440)),
          ('technology tree', game('techtree.py', 0)), ('technology tree, HD text', game('techtree.py', 1)),
          ('arrow keys', game('keys.py')), ('arrow keys, base game', game('keys.py', 'Battlegrounds.exe')),
          ('focus and screens', game('screens.py')), ('focus and screens with zoom, base game', game('screens.py', 'Battlegrounds.exe', 1)),
          ('mouse lock', game('mouse.py')), ('mouse lock, base game, windowed', game('mouse.py', 'Battlegrounds.exe', 'windowed')),
          ('window, closing in the intro, odd settings', game('window.py')),
          ('menus without freezes', game('menus.py')), ('menus without freezes, base game', game('menus.py', 'Battlegrounds.exe')),
          ('driver that crashes at the start', game('safestart.py')),
          ('partial updates in every renderer', game('partial.py')),
          ('renderers and quitting', game('renderers.py'))]
ef = 'battlegrounds_x2.exe'
has_ef = os.path.exists(os.path.join(os.environ.get('SWGB_GAME') or os.path.join(here, '..', '..', '..', '_test_ef', 'Game'), ef))
eftests = [('Expanding Fronts: ' + n, game(*a)) for n, a in (
    ('smooth fog', ('fog.py', ef)), ('zoom', ('zoom.py', ef, 0)), ('zoom with HD text', ('zoom.py', ef, 1)), ('zoom and menus', ('dialog.py', ef)),
    ('tooltip while zoomed', ('tooltip.py', ef)), ('technology tree', ('techtree.py', ef, 1)), ('HD text', ('hdtext.py', ef)),
    ('focus and screens', ('screens.py', ef, 1)), ('mouse lock', ('mouse.py', ef)), ('menus without freezes', ('menus.py', ef)))]
everything = offline + nogame + ingame + eftests

# which tests a source file needs (the first that fits); a file not listed here needs all of them
NEEDS = [(r'src/launcher/|docs/|\.md$|^\.|package\.sh', ''),
         (r'ddraw/text(layer|overlay)', 'hdtext zoom dialog tooltip techtree'), (r'ddraw/effects', 'fog camera'),
         (r'ddraw/zoom', 'zoom dialog tooltip partial screens'), (r'ddraw/(resources|slp)', 'techtree tooltip'),
         (r'ddraw/patches', 'camera fog zoom dialog tooltip techtree screens mouse'),
         (r'ddraw/(presenter|backends/)|shaders', 'vkcheck partial renderers safestart'), (r'ddraw/window', 'keys mouse screens window dialog'),
         (r'ddraw/(audiofix|netfix)|src/dsound/', 'sanitize menus'), (r'ddraw/video', 'window'),
         (r'ddraw/(capture|diag|crash)', 'sanitize renderers')]


def changed():
    git = lambda *a: subprocess.run(['git', '-C', here, *a], capture_output=True, text=True).stdout.split('\n')
    root = git('rev-parse', '--show-toplevel')[0]
    files = [f for f in git('-C', root, 'diff', '--name-only', 'HEAD') + git('-C', root, 'ls-files', '--others', '--exclude-standard') if f]
    words = set()
    for f in files:
        own = re.fullmatch(r'tools/test/(\w+)\.(py|sh)', f)
        if own and own.group(1) == 'run': continue
        need = next((n for p, n in NEEDS if re.search(p, f)), None)
        if own and any(own.group(0).rsplit('/')[-1] in c for _, cmd in everything for c in cmd): need = own.group(1)
        if need is None: print('%s: all tests' % f); return None
        words |= set(need.split())
    return words


def pick(words):
    """tests with one of the words in the name or as their script"""
    scripts = lambda cmd: [os.path.splitext(os.path.basename(c))[0] for c in cmd[1:]]
    return [(n, c) for n, c in everything if any(w in scripts(c) or w.lower() in n.lower() for w in words)]


LAST = os.path.join(here, '..', '..', 'build', 'failed_tests.txt')
if mode == 'quick': chosen = offline
elif mode == 'all': chosen = everything
elif mode == 'ef': chosen = offline + eftests
elif mode == 'failed':
    names = open(LAST, encoding='utf-8').read().split('\n') if os.path.exists(LAST) else []
    chosen = [t for t in everything if t[0] in names]
elif mode == 'changed':
    words = changed()
    scripts = everything if words is None else [t for t in everything if any(os.path.splitext(os.path.basename(c))[0] in words for c in t[1])]
    chosen = offline + [t for t in scripts if t not in offline]
else:
    chosen = pick(args)
    if not chosen: sys.exit('no test with that name')
if not chosen: sys.exit('nothing failed last time')
if '--list' in sys.argv:
    print('\n'.join(n for n, _ in chosen)); sys.exit()
failed = []
if not has_ef and any(t in eftests for t in chosen):
    # a release must have been tested with it: missing is no pass
    print('FAIL  Expanding Fronts was not tested: there is no copy of it in ../_test_ef/Game')
    failed.append('Expanding Fronts (no copy)'); chosen = [t for t in chosen if t not in eftests]
if any(t in ingame + eftests for t in chosen):      # another program's fault otherwise, test after test
    sys.path.insert(0, here); import gamelib
    if gamelib.running(): sys.exit('a game is running: close it first')


def report(name, code, text, t):
    print('%s  %s (%.0f s)' % ('ok  ' if code == 0 else 'FAIL', name, t), flush=True)
    if code:
        failed.append(name); print('      ' + text.strip().replace('\n', '\n      '), flush=True)


t0 = time.time()
beside = [t for t in chosen if t in offline + nogame]        # they need neither mouse nor screen: at the same time
runs = [(n, subprocess.Popen(c, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)) for n, c in beside]
for n, p in runs:
    out = p.communicate()[0]; report(n, p.returncode, out, time.time() - t0)
for n, c in chosen:
    if (n, c) in beside: continue
    t = time.time(); r = subprocess.run(c, capture_output=True, text=True); report(n, r.returncode, r.stdout + r.stderr, time.time() - t)
os.makedirs(os.path.dirname(LAST), exist_ok=True)
open(LAST, 'w', encoding='utf-8').write('\n'.join(failed))
print(('all ok' if not failed else 'FAILED: ' + ', '.join(failed)) + ' (%d tests, %.0f min)' % (len(chosen), (time.time() - t0) / 60))
sys.exit(1 if failed else 0)
