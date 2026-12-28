"""The other versions of the game. All have the same data and the same code as GOG's
current one, which the other tests use.
- GOG's version of 2014: its win32.dll keeps Clone Campaigns from starting. The launcher
  starts a copy of the program that loads a corrected file; win32.dll stays as it is.
  Needs that file in ../swgb-versions/gog-old/Game.
- Steam: the code is encrypted in the file. Here a stand-in made from GOG's programs:
  scrambled, and restored by a last section when it starts. (The real ones need Steam.)
usage: versions.py [gog] [steam]"""
import os
import sys
os.environ.setdefault('SWGB_BESIDE', '1')
from gamelib import *

parts = [a for a in sys.argv[1:] if a in ('gog', 'steam')] or ['gog', 'steam']
bad = []


def check(what, ok):
    print(('ok    ' if ok else 'WRONG ') + what, flush=True)
    if not ok: bad.append(what)


def play(name, exe, mm):
    with Session(exe=exe) as s:
        log = s.log()
        check(name + ': recognized', 'loaded into Unknown' not in log and re.search(r'widescreen: (\d+)/\1 immediate', log) is not None)
        check(name + ': every change of the engine is in place', re.search(r'engine: \d\d changes in place, none left out', log) is not None)
        check(name + ': sound separate from Windows', 'mixer functions redirected (%s)' % mm in log)
        s.campaign(); check(name + ': a mission runs', s.alive() and 'screen: Game Screen' in s.log())
        grab().save('version_%s.png' % name.replace(' ', '_'))


made = []
try:
    if 'gog' in parts:
        music, kept = os.path.join(GAME, 'win32.dll'), os.path.join(GAME, 'win32.dll.kept')
        if not os.path.exists(OLD_MUSIC): check("GOG's old win32.dll is not here: not tested", False)
        else:
            shutil.copy2(music, kept)
            try:
                put(OLD_MUSIC, 'win32.dll')
                exe = launched('battlegrounds_x1.exe'); made += [exe, 'swgbm.dll']
                check('old GOG: a copy is started', exe == 'battlegrounds_x1.swgbm.exe')
                play('old GOG', exe, 'SWGBM.dll')
                launcher('install', os.path.abspath(GAME))
                exe = os.path.join(GAME, 'battlegrounds_x1.exe'); when = os.stat(exe)
                try:            # Windows remembers by the file's date that this one had no manifest
                    put(exe, 'battlegrounds_x1.exe'); os.utime(exe)
                    play('old GOG from its shortcut', 'battlegrounds_x1.exe', 'WIN32.dll')
                finally:
                    os.utime(exe, ns=(when.st_atime_ns, when.st_mtime_ns)); launcher('uninstall', os.path.abspath(GAME))
                check('old GOG: win32.dll untouched', open(music, 'rb').read() == open(OLD_MUSIC, 'rb').read())
            finally: os.replace(kept, music)
        # "Run as administrator" set for the program: a manifest beside it asks for the same
        exe = os.path.join(GAME, 'battlegrounds_x1.exe'); asks = exe + '.manifest'; when = os.stat(exe)
        try:
            put(exe, 'battlegrounds_x1.exe'); os.utime(exe)
            open(asks, 'w').write('<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0"><trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security><requestedPrivileges>'
                                  '<requestedExecutionLevel level="requireAdministrator" uiAccess="false"/></requestedPrivileges></security></trustInfo></assembly>')
            made.append('battlegrounds_x1.swgbm.exe')
            check('a program that wants administrator rights: a copy is started', launcher('start', os.path.abspath(exe)).splitlines()[-1] == 'battlegrounds_x1.swgbm.exe')
        finally: os.remove(asks); os.utime(exe, ns=(when.st_atime_ns, when.st_mtime_ns))
    if 'steam' in parts:
        for source, exe, mm in (('battlegrounds_x1.exe', 'steam_x1.exe', 'WIN32.dll'), ('Battlegrounds.exe', 'steam_base.exe', 'WINMM.dll')):
            standin(os.path.join(GAME, source), os.path.join(GAME, exe)); made.append(exe)
            copy = launched(exe, '4gb'); made.append(copy)       # Steam's do not take 4 GB
            check('%s: a copy is started' % exe, copy == exe[:-4] + '.swgbm.exe')
            play('Steam ' + ('Clone Campaigns' if '_x1' in exe else 'base game'), copy, mm)
finally:
    for f in made:
        if os.path.exists(os.path.join(GAME, f)): os.remove(os.path.join(GAME, f))
print('\n'.join(bad) if bad else 'ok')
sys.exit(1 if bad else 0)
