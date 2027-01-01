"""Runs the tests.   usage: run.py [quick|all|changed|ef|failed|name...]
  quick    without the game, about 20 s: text layer against known pictures, sprite reader, mod manager
  all      also in the real game, and in Expanding Fronts (about 20 minutes; takes over mouse and screen)
  changed  quick, and the game tests for the files changed since the last commit
  ef       quick, and only Expanding Fronts in the real game (about 4 minutes)
  failed   those that failed last time
  name...  those with one of the words in their name or command: run.py fog tooltip
--list shows the choice without running it, --free leaves out the tests that need
the mouse and the screen, --screen runs only those, --single runs one test after another on the screen.
--version=steam, gog-old or steam-real: the game tests with the program of that version of
the game (gamelib.as_version). Expanding Fronts brings its own programs and is left out.
steam-real uses Steam's own programs, one at a time: Steam must be running (about 20 minutes).
--wine: under Wine on Linux (started by wine.sh), one game at a time.
Several games run at once, most of them beside the visible screen (agent.cpp), each
worker in a light copy of the game folders in ../_test_slots."""
import contextlib
import os
import re
import shutil
import subprocess
import sys
import threading
import time

if sys.version_info < (3, 15): sys.exit('The tests need Python 3.15, this is %d.%d: py -3.15 tools/test/run.py' % sys.version_info[:2])
WINE = '--wine' in sys.argv
if not WINE: import userdotnet

here = os.path.dirname(os.path.abspath(__file__))
bash = r'C:\Program Files\Git\bin\bash.exe'
args = [a for a in sys.argv[1:] if not a.startswith('--')] or ['quick']
mode = args[0]
script = lambda name, *a: [bash, os.path.join(here, name), *map(str, a)]
game = lambda name, *a: [sys.executable, os.path.join(here, name), *map(str, a)]
offline = [('text layer, screens like the game', script('textlayer.sh', 500, 2, 4, 6, 8)), ('text layer, overlapping texts', script('textlayer.sh', 500, 1, 3, 5, 7)),
           ('text layer, partly covered text', script('textlayer.sh', 'cut')), ('text layer, eight messages', script('textlayer.sh', 'messages')), ('text layer, nothing left of a hint', script('textlayer.sh', 'leftovers')), ('text layer, scrolling the technology tree', script('textlayer.sh', 'tree')), ('memory for the recording of diagnostics', script('textlayer.sh', 'recording')),
           ('renderers left out after failures', script('guard.sh')), ('a crash at the start, a driver that refuses', script('failures.sh')),
           ('sprite reader with damaged data', script('slpfuzz.sh', 10)),
           ("the engine's number conversion", script('ftol.sh')), ("the engine's calculations in large battles", script('largebattle.sh')), ('what is left of a text', script('textkept.sh')),
           ('log lines of both DLLs', script('logtest.sh')),
           ('personal data check', [sys.executable, os.path.join(here, '..', 'check_personal.py'), '--test']),
           ('launcher texts in other languages', [sys.executable, os.path.join(here, '..', 'check_lang.py')]), ('documents', [sys.executable, os.path.join(here, '..', 'check_docs.py')]),
           ('mod manager', ['dotnet', 'run', '--project', os.path.join(here, 'mods')]),
           ('launcher window, drawn without a screen', ['dotnet', 'run', '--project', os.path.join(here, 'window'), '--', os.path.join(here, '..', '..', 'build', 'window')])]
# no game either, but only when a part of the DLLs is tested: small windows, and all cores for half a minute
nogame = [('random calls with sanitizers', script('sanitize.sh')), ('Vulkan validation', script('vkcheck.sh'))]
ingame = [('panels of all civilizations, Clone Campaigns', game('panels.py', 'battlegrounds_x1.exe')), ('panels of all civilizations, base game', game('panels.py', 'Battlegrounds.exe')), ('camera, fog pattern', game('camera.py', 0)), ('camera, smooth fog', game('camera.py', 1)), ('camera, 120 Hz', game('camera.py', 1, 'auto', 120)), ('camera, 120 Hz option at 60 Hz', game('camera.py', 1, 'auto', 60)), ('screens at 75 and 144 Hz', game('rate.py')), ('zoom', game('zoom.py', 0)), ('zoom with HD text', game('zoom.py', 1)), ('battle that starts zoomed out', game('zoomstart.py')), ('zoom keys', game('zoomkeys.py')), ('zoom keys, base game', game('zoomkeys.py', 'Battlegrounds.exe')),
          ('only the visible part is drawn', game('zoomview.py', 1)), ('only the visible part is drawn, base game', game('zoomview.py', 'Battlegrounds.exe', 0)), ('hint while zoomed', game('hint.py')), ('hint while zoomed, base game', game('hint.py', 'Battlegrounds.exe', 0)),
          ('smooth fog while scrolling', game('fog.py')), ('smooth fog while scrolling, base game', game('fog.py', 'Battlegrounds.exe')), ('HD text: databank, cards, scores', game('hdtext.py')), ('zoom and menus', game('dialog.py')),
          ('tooltip while zoomed', game('tooltip.py')), ('tooltip while zoomed, base game', game('tooltip.py', 'Battlegrounds.exe', 0)),
          ('technology tree, 1440 lines', game('techtree.py', 1, 1440)),
          ('technology tree', game('techtree.py', 0)), ('technology tree, HD text', game('techtree.py', 1)),
          ('arrow keys', game('keys.py')), ('arrow keys, base game', game('keys.py', 'Battlegrounds.exe')),
          ('focus and screens', game('screens.py')), ('focus taken from another program', game('behind.py')), ('Alt+Tab pauses the battle', game('alttab.py')), ('Alt+Tab pauses the battle, base game', game('alttab.py', 'Battlegrounds.exe')), ('focus and screens with zoom, base game', game('screens.py', 'Battlegrounds.exe', 1)),
          ('leaving the game on Wayland', game('wayland.py')), ('leaving the game on Wayland, base game', game('wayland.py', 'Battlegrounds.exe')), ('mouse lock', game('mouse.py')), ('mouse lock, base game, windowed', game('mouse.py', 'Battlegrounds.exe', 'windowed')),
          ('window, closing in the intro, odd settings', game('window.py')),
          ('menus without freezes', game('menus.py')), ('every press of the pause key counts', game('pausekey.py')), ('scrolling with Ctrl, Alt or Shift', game('scrollkeys.py')), ('scrolling with Ctrl, Alt or Shift, base game', game('scrollkeys.py', 'Battlegrounds.exe', 'picture')), ('menus without freezes, base game', game('menus.py', 'Battlegrounds.exe')),
          ('first start without a wait', game('start.py')), ('first start without a wait, base game', game('start.py', 'Battlegrounds.exe')),
          ('only the picture', game('picture.py')), ('automatic filter', game('autofilter.py')),
          ('autosave', game('autosave.py')), ('autosave, 20 fps', game('autosave.py', '20')), ('autosave, base game', game('autosave.py', 'Battlegrounds.exe')),
          ('saved game backups', game('savebackup.py')), ('saved game backups, base game', game('savebackup.py', 'Battlegrounds.exe')),
          ('names and chat while typing', game('inputline.py')), ('names and chat while typing, base game', game('inputline.py', 'Battlegrounds.exe')),
          ('the same view in all games', game('viewlimit.py')), ('the same view in all games, base game', game('viewlimit.py', 'Battlegrounds.exe')),
          ('Save Game with zoom', game('savezoom.py', 1)), ('Save Game with zoom, base game', game('savezoom.py', 'Battlegrounds.exe', 0)), ('scenario editor with zoom', game('savezoom.py', 'editor', 1)),
          ("GOG's old version", game('versions.py', 'gog')), ('Steam version (stand-in)', game('versions.py', 'steam')),
          ('4 GB option', game('fourgb.py')), ('4 GB option, base game', game('fourgb.py', 'Battlegrounds.exe')),
          ('driver that crashes at the start', game('safestart.py')), *(('network game: ' + n, game('multiplayer.py', *a)) for n, *a in (
              ('the same camera for all', 'rule'), ('a view for one player only', 'ownview'), ('even scrolling', 'scroll'), ('8 players', 'eight'), ('4 players and 4 computers', 'four'), ('2 players and 6 computers', 'two'), ('a player who vanishes', 'vanished'), ('the host vanishes', 'host'), ('leaving and playing again', 'again'),
              ('saved and loaded', 'saved'), ('base game, Gungans', 'base', 'gungans'), ('short turns', 'fast', 'fastline'), ('short turns, everyone with the mod', 'fastall'), ('a bad line', 'line'), ('lost messages', 'lost'), ('the start on a bad line', 'begins'), ('two changes in a row', 'overlap'),
              ('a player who is away', 'away'), ('behind the menu and in another program', 'menu'), ('behind the menu and in another program, base game', 'menu_base'), ('all options against none', 'settings'), ('without the mod', 'unmodded'), ('4 GB and Steam', 'versions'), ('differences are noticed', 'difference'), ('the unlucky number at the start', 'unlucky'), ('the unlucky number at the start, base game', 'unlucky_base'), ('the host does not answer', 'noanswer'), ('the host does not answer, base game', 'noanswer_base'))),
          ('nothing grows from battle to battle', game('leaks.py')),
          ('partial updates', game('partial.py', 'd3d11')), ('partial updates in the other renderers', game('partial.py', 'd3d12', 'vulkan', 'd3d10', 'opengl', 'software')),
          ('renderers and quitting', game('renderers.py')), ('refresh rate, measured', game('screenrate.py'))]
if WINE: ingame.append(('on the screen under Wine', game('onwine.py')))
ef = 'battlegrounds_x2.exe'
has_ef = os.path.exists(os.path.join(os.environ.get('SWGB_GAME') or os.path.join(here, '..', '..', '..', '_test_ef', 'Game'), ef))
eftests = [('Expanding Fronts: ' + n, game(*a)) for n, a in (
    ('camera, fog pattern', ('camera.py', ef, 0)), ('camera, smooth fog, 75 Hz', ('camera.py', ef, 1, 'auto', 75)), ('camera, 144 Hz', ('camera.py', ef, 0, 'auto', 144)), ("camera at EF's resolution", ('camera.py', ef, 0, 'own')),
    ('smooth fog', ('fog.py', ef)), ('zoom', ('zoom.py', ef, 0)), ('zoom with HD text', ('zoom.py', ef, 1)), ('zoom and menus', ('dialog.py', ef)), ("zoom at EF's resolution", ('efzoom.py', ef, 0)), ("zoom at EF's resolution, HD text", ('efzoom.py', ef, 1)), ('battle that starts zoomed out', ('zoomstart.py', ef)), ('zoom keys', ('zoomkeys.py', ef)), ('only the picture', ('picture.py', ef)), ('network game: the same camera for all', ('multiplayer.py', 'rule_ef')), ('network game: even scrolling', ('multiplayer.py', 'scroll_ef')), ('network game: behind the menu and in another program', ('multiplayer.py', 'menu_ef')), ("zoom keys at EF's resolution", ('zoomkeys.py', ef, 'own')), ('saved game backups', ('savebackup.py', ef)),
    ('the same view in all games', ('viewlimit.py', ef)), ("the same view in all games, EF's resolution", ('viewlimit.py', ef, 'own')), ('a crash is in the log', ('efcrash.py', ef)),
    ('only the visible part is drawn', ('zoomview.py', ef, 1)), ('hint while zoomed', ('hint.py', ef)),
    ('tooltip while zoomed', ('tooltip.py', ef)), ('technology tree', ('techtree.py', ef, 1)), ('HD text', ('hdtext.py', ef)),
    ('4 GB option', ('fourgb.py', ef)), ('names and chat while typing', ('inputline.py', ef)), ('Save Game with zoom', ('savezoom.py', ef, 1)), ('first attack', ('firstattack.py', ef)), ('network game', ('multiplayer.py', 'ef')), ('network game, the unlucky number at the start', ('multiplayer.py', 'unlucky_ef')), ('network game, somebody joins', ('multiplayer.py', 'join_ef')), ('network game, the host does not answer', ('multiplayer.py', 'noanswer_ef')),
    ('focus and screens', ('screens.py', ef, 1)), ('Alt+Tab pauses the battle', ('alttab.py', ef)), ('leaving the game on Wayland', ('wayland.py', ef)), ('the panels of all civilizations', ('panels.py', ef)), ('mouse lock', ('mouse.py', ef)), ('menus without freezes', ('menus.py', ef)), ('every press of the pause key counts', ('pausekey.py', ef)), ('scrolling with Ctrl, Alt or Shift', ('scrollkeys.py', ef)), ('autosave', ('autosave.py', ef)), ('nothing grows from battle to battle', ('leaks.py', ef)), ('first start without a wait', ('start.py', ef)))]
everything = offline + nogame + ingame + eftests

# which tests a source file needs (the first that fits); a file not listed here needs all of them
NEEDS = [(r'ddraw/inputline', 'inputline'), (r'src/launcher/Core/(Installer|CdMusic|GameStart)', 'versions fourgb'), (r'SaveBackups|ddraw/savebackup', 'savebackup autosave'), (r'src/launcher/Lang|tools/(check_lang|cstext)', ''), (r'src/launcher/|docs/|\.md$|^\.|package\.sh|test/(launcher\.ps1|userdotnet|linux\.sh|wine|onwine|window/|mods/)', ''),
         (r'ddraw/text(layer|overlay)', 'leaks hdtext zoom zoomview savezoom dialog tooltip techtree'), (r'ddraw/effects', 'fog camera leaks'),
         (r'ddraw/dialoglayer', 'dialog viewlimit zoom zoomview savezoom tooltip techtree menus leaks screens mouse multiplayer'), (r'ddraw/camera', 'viewlimit multiplayer'), (r'ddraw/zoom', 'viewlimit zoom zoomkeys efzoom zoomstart zoomview hint savezoom dialog tooltip partial screens'), (r'ddraw/(resources|slp)', 'panels techtree tooltip savebackup savezoom'),
         (r'ddraw/patches', 'firstattack panels inputline scrollkeys camera rate fog zoom zoomview hint savezoom dialog tooltip techtree screens alttab mouse autosave start menus multiplayer'), (r'ddraw/netlog', 'multiplayer autosave mouse'), (r'ddraw/(mapground|netturn|netlost)', 'multiplayer'), (r'test/(peer|netstate)\.py', 'multiplayer'),
         (r'ddraw/(presenter|backends/)|shaders', 'vkcheck autofilter partial renderers screenrate safestart inputline'), (r'ddraw/window', 'keys pausekey zoomkeys mouse screens behind alttab wayland window dialog inputline savezoom'),
         (r'ddraw/(audiofix|netfix)|src/dsound/', 'sanitize menus versions multiplayer'), (r'ddraw/video', 'window'),
         (r'ddraw/crash', 'efcrash failures sanitize renderers'), (r'ddraw/(capture|diag)', 'sanitize textlayer renderers'), (r'ddraw/dllmain', 'versions menus start autosave sanitize')]


def changed():
    git = lambda *a: subprocess.run(['git', '-C', here, *a], capture_output=True, text=True, errors='replace').stdout.split('\n')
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


WORKERS = int(os.environ.get('SWGB_WORKERS') or max(1, min(4, (os.cpu_count() or 2) // 3)))      # games beside the screen
NETS = int(os.environ.get('SWGB_NETS') or max(1, WORKERS - 1))        # network games beside them
GAMES = max(8, (os.cpu_count() or 2) - 2)                        # games at once; with more of them, messages come late and the turns get longer
LAST = os.path.join(here, '..', '..', 'build', 'failed_tests.txt')
if mode == 'quick': chosen = offline
elif mode == 'all': chosen = everything
elif mode == 'ef': chosen = offline + eftests
elif mode == 'failed':
    names = open(LAST).read().split('\n') if os.path.exists(LAST) else []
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
if not has_ef and not WINE and any(t in eftests for t in chosen):
    # a release must have been tested with it: missing is no pass
    print('FAIL  Expanding Fronts was not tested: there is no copy of it in ../_test_ef/Game')
    failed.append('Expanding Fronts (no copy)'); chosen = [t for t in chosen if t not in eftests]
# only on the screen: the pointer, the focus and the window themselves, and the renderers
# whose picture can't be read from inside a hidden game (agent.cpp)
SCREEN = ('mouse', 'screens', 'behind', 'window', 'keys', 'renderers', 'alttab', 'screenrate')
on_screen = lambda t: os.path.splitext(os.path.basename(t[1][1]))[0] in SCREEN or 'software' in t[1]
games = [t for t in chosen if t in ingame + eftests]
version = next((a.split('=')[1] for a in sys.argv if a.startswith('--version=')), None)
if version:
    if version not in ('steam', 'gog-old', 'steam-real'): sys.exit('no version ' + version)
    if '--single' in sys.argv: sys.exit('--version needs the workers, without --single')
    os.environ['SWGB_VERSION'] = version
    chosen = games = [t for t in games if t not in eftests and not t[1][1].endswith(('versions.py', 'fourgb.py', 'multiplayer.py'))]
if WINE:
    # Without those that need the launcher, tkinter or the picture on the screen; onwine.py has their
    # parts that work there; and without the imitation of Wayland, whose window for input methods
    # Wine doesn't show to another process. Expanding Fronts when the game folder has it.
    asked = games
    chosen = games = [t for t in games if (t not in eftests or has_ef) and not (on_screen(t) and 'onwine.py' not in t[1][1]) and not (t[1][1].endswith(('versions.py', 'fourgb.py', 'inputline.py', 'wayland.py')) or 'versions' in t[1])]
    left = [n for n, t in asked if (n, t) not in games]
    if left: print('left out under Wine: ' + ', '.join(left))
    if not games: sys.exit('no test left')
if '--screen' in sys.argv: chosen = games = [t for t in games if on_screen(t)]
if '--free' in sys.argv:
    left = [t for t in games if on_screen(t)]; games = [t for t in games if t not in left]
    if left: print('left out, they need the screen: ' + ', '.join(n for n, _ in left))
if games:                                           # another program's fault otherwise, test after test
    sys.path.insert(0, here); import gamelib
    for _ in range(20):                             # that of the last run may still be closing
        if not gamelib.running(): break
        time.sleep(.5)
    else: sys.exit('a game is running: close it first')
    # the launcher's part (gamelib.launcher): once for all workers, which cannot build in one folder at once
    if not WINE: subprocess.run(['dotnet', 'build', '-v', 'q', os.path.join(here, 'mods')], stdout=subprocess.DEVNULL, check=True); os.environ['SWGB_BUILT'] = '1'


def slot(n):
    """a copy of the game folders for one worker"""
    return gamelib.copies(os.path.join(here, '..', '..', '..', '_test_slots', str(n)), any(t in eftests for t in games))


def report(name, code, text, t):
    print('%s  %s (%.0f s)' % ('ok  ' if code == 0 else 'FAIL', name, t), flush=True)
    for l in text.splitlines():                     # what was not tested must not look like a pass
        if not code and l.strip().startswith('left out'): print('      ' + l.strip(), flush=True)
    if code:
        failed.append(name); print('      ' + text.strip().replace('\n', '\n      '), flush=True)


t0 = time.time()
beside = [t for t in chosen if t in offline + nogame]        # they need neither mouse nor screen: at the same time
# These record in real time or start all renderers: beside the others, on a busy PC, they came too late
calm = lambda c: 'recording' in c or c[-1].endswith('failures.sh')
for wave in (False, True):
    runs = [(n, subprocess.Popen(c, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')) for n, c in beside if calm(c) == wave]
    for n, p in runs:
        out = p.communicate()[0]; report(n, p.returncode, out, time.time() - t0)
lock, count = threading.Lock(), len(games)


class Room:
    """Waits until the PC has room for this many more games. Who came first goes first, so a match of eight gets its turn."""
    free, turn, line = GAMES, threading.Condition(), []

    def __init__(self, command):
        self.games = max({'eight': 8, 'four': 4, 'host': 3, 'rule': 3, 'rule_ef': 3}.get(c, 2) for c in command) if command[1].endswith('multiplayer.py') else 1

    def __enter__(self):
        with Room.turn:
            Room.line.append(self)
            Room.turn.wait_for(lambda: Room.line[0] is self and Room.free >= self.games)
            Room.line.pop(0); Room.free -= self.games; Room.turn.notify_all()

    def __exit__(self, *_):
        with Room.turn: Room.free += self.games; Room.turn.notify_all()


def play(tests, n, own=False):
    """one worker: a slot of its own, or (n = 0) the test copies themselves on the screen;
    own: network games, whose players have their own copies"""
    top = None if own else slot(n) if n else slot('screen') if version else None
    while True:
        with lock:
            if not tests: break
            name, c = tests.pop(0)
        env = dict(os.environ, SWGB_BESIDE='1', SWGB_EF_HELD='1')
        if n: env.update(SWGB_BACKGROUND='1', SWGBM_AWAY=str(-4000 - 4000 * n))
        else: env.pop('SWGB_BACKGROUND', None); env.pop('SWGBM_AWAY', None)       # multiplayer.py sets them, and is imported below
        if own: env.update(SWGB_NET=str(n - WORKERS), SWGB_RUN=str(os.getpid()))
        if top: env.update(SWGB_GAME=os.path.join(top, 'EF' if (name, c) in eftests else 'Game'))
        with Room(c): t = time.time(); r = subprocess.run(c, capture_output=True, text=True, errors='replace', env=env)
        with lock: report(name, r.returncode, r.stdout + r.stderr, time.time() - t)
    if top: shutil.rmtree(top)


if games:
    # a screen that is off shows no pictures, not even those of the hidden games: wake it, and keep it on until the end
    import ctypes
    ctypes.windll.kernel32.SetThreadExecutionState(0x80000003)
    for d in (1, -1): ctypes.windll.user32.mouse_event(1, d, 0, 0, 0)
    time.sleep(3)

if WINE:
    for n, c in games:
        own = 'onwine.py' in c[1]
        env = dict(os.environ, SWGB_WINE='1', SWGB_BESIDE='1', SWGBM_AWAY='0', **({} if own else {'SWGB_BACKGROUND': '1'}))
        t = time.time(); r = subprocess.run(c, capture_output=True, text=True, errors='replace', env=env); report(n, r.returncode, r.stdout + r.stderr, time.time() - t)
        if own: print(r.stdout, flush=True)
elif '--single' in sys.argv:
    for n, c in games:
        t = time.time(); r = subprocess.run(c, capture_output=True, text=True, errors='replace'); report(n, r.returncode, r.stdout + r.stderr, time.time() - t)
elif games:
    os.environ['SWGB_BESIDE'] = '1'; import importlib; importlib.reload(gamelib); gamelib.Agent.build()
    # Expanding Fronts has one set of settings for all copies: the tests with others come last
    last = [t for t in games if (t[1][1].endswith(('fog.py', 'efzoom.py')) or 'own' in t[1]) and t in eftests]
    # and these measure when each picture comes: not beside the busy ones (software renderer)
    timed = [t for t in games if t[1][1].endswith(('camera.py', 'rate.py'))]
    timed_own = [t for t in timed if t in last]; timed = [t for t in timed if t not in last]; last = [t for t in last if t not in timed_own]
    turns = [t for t in games if 'fast' in t[1]]      # and these how long the turns get, which is longer beside any other match
    first = sorted((t for t in games if t not in last + timed + timed_own + turns), key=lambda t: -('renderers' in t[1][1] or 'partial' in t[1][1]))     # the long ones first
    with_ef = any(t in eftests for t in games)
    lan = contextlib.nullcontext()
    if any(t[1][1].endswith('multiplayer.py') for t in games): import multiplayer; lan = multiplayer.Lan()
    try:
      with lan:
        for part, values in ((timed, {}), (timed_own, {'Resolution Patch Enabled': 1}), (turns, {}), (first, {}), (last, {'Resolution Patch Enabled': 1})):
            if not part: continue
            if with_ef: gamelib.EfRegistry.set(values)
            # network games: only the way into the battle must be one after another (multiplayer.Door)
            net = [t for t in part if t[1][1].endswith('multiplayer.py')]
            back, front = [t for t in part if not on_screen(t) and t not in net], [t for t in part if on_screen(t)]
            workers = [threading.Thread(target=play, args=(back, n + 1)) for n in range(min(WORKERS, len(back)))] + [threading.Thread(target=play, args=(net, WORKERS + 1 + n, True)) for n in range(min(NETS, len(net)))] + ([threading.Thread(target=play, args=(front, 0))] if front else [])
            if version == 'steam-real':                 # its programs allow one game at a time
                if back: play(back, 1)
                if front: play(front, 0)
                continue
            for w in workers: w.start()
            for w in workers: w.join()
    finally:
        if with_ef: gamelib.EfRegistry.restore()
os.makedirs(os.path.dirname(LAST), exist_ok=True)
open(LAST, 'w').write('\n'.join(failed))
print(('all ok' if not failed else 'FAILED: ' + ', '.join(failed)) + ' (%d tests, %.0f min)' % (len(beside) + count, (time.time() - t0) / 60))
sys.exit(1 if failed else 0)
