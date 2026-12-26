"""Several hidden games at once, each driven by a process of its own (gamelib is made for one game).
    with Peer(folder, 0, Display__Renderer='d3d9') as p: p('s.menu(364, 214)')"""
import os
import pickle
import subprocess
import sys


class Peer:
    def __init__(self, folder, place, exe='battlegrounds_x1.exe', env=None, **settings):
        # Windows' coordinates end at 32767: from the sixth game on, to the right of the screens
        away = -8000 - 4000 * place if place < 5 else 12000 + 4000 * (place - 5)
        env = dict(os.environ, SWGB_GAME=folder, SWGB_BACKGROUND='1', SWGBM_AWAY='0' if os.environ.get('SWGB_WINE') == '1' else str(away), **(env or {}))
        self.p = subprocess.Popen([sys.executable, os.path.abspath(__file__), exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=env)
        self.send(settings)

    def send(self, what): pickle.dump(what, self.p.stdin); self.p.stdin.flush()

    def answer(self):
        """the result of what was sent last"""
        try: ok, value = pickle.load(self.p.stdout)
        except EOFError: raise RuntimeError('the process of a game ended') from None
        if not ok: raise RuntimeError(value)
        return value

    def __call__(self, code): self.send(code); return self.answer()
    def __enter__(self): return self

    def __exit__(self, *exc):
        try: self.p.stdin.close(); self.p.wait(30)
        except (OSError, subprocess.TimeoutExpired): pass


def serve():
    import random
    import gamelib
    import netstate
    out, sys.stdout = sys.stdout.buffer, sys.stderr

    def reply(ok, value): pickle.dump((ok, value), out); out.flush()
    here = dict(vars(gamelib))
    with gamelib.Session(exe=sys.argv[1], **pickle.load(sys.stdin.buffer)) as here['s']:
        here['n'] = netstate.Net(here['s'].p._handle, sys.argv[1].lower().startswith('battlegrounds.')); here['random'] = random
        reply(True, here['s'].p.pid)
        while True:
            try: code = pickle.load(sys.stdin.buffer)
            except EOFError: break
            try:
                try: value = eval(compile(code, '<peer>', 'eval'), here)
                except SyntaxError: value = exec(code, here)
                reply(True, value)
            except Exception as e:
                ended = here['s'].p.poll()
                reply(False, '%s: %r' % (code[:80], e) + ('' if ended is None else ', the game ended with code %#x; its log: %s' % (ended, here['s'].log()[-1500:])))


if __name__ == '__main__': serve()
