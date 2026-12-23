"""Looks for personal data before it becomes public: the Windows user name, the
owner's e-mail address, user folders and access tokens.
usage: check_personal.py --push       commits about to be pushed (from .githooks/pre-push)
       check_personal.py --since REF  commits since REF
       check_personal.py FILE...      finished files, as ASCII and as UTF-16
       check_personal.py --test
The names to look for come from this PC, so none of them is written here. Only the
kind and the place of a find are printed."""
import os
import re
import subprocess
import sys

git = lambda *a: subprocess.run(['git', *a], capture_output=True, check=True).stdout
PLACEHOLDER = rb'(?!(?:public|default|name|user|username|you|yourname|runneradmin)\b)'
ALWAYS = [('user folder', rb'(?i)\bUsers[\\/]+' + PLACEHOLDER + rb'[a-z0-9][\w.~-]+'),
          ('GitHub token', rb'gh[pousr]_[A-Za-z0-9]{30,}|github_pat_\w{30,}'),
          ('private key', rb'-----BEGIN [A-Z ]*PRIVATE KEY-----')]
TEXT = [('e-mail address', rb'(?i)\b[\w.+-]+@(?!(?:users\.)?noreply\.github\.com|anthropic\.com|example\.)(?:[a-z0-9-]+\.)+[a-z]{2,}\b')]
BINARY = [('e-mail address', rb'(?i)\b[\w.+-]{3,}@(?:gmail|outlook|hotmail|yahoo|proton|icloud)\.[a-z]{2,}')]


def own():
    """what identifies the person at this PC"""
    mail = subprocess.run(['git', 'config', '--global', 'user.email'], capture_output=True, text=True).stdout.strip()
    words = {'Windows user name': os.environ.get('USERNAME', ''), 'own e-mail address': '' if 'noreply' in mail else mail.split('@')[0]}
    return [(k, rb'(?i)(?<![a-z0-9])' + re.escape(w.encode()) + rb'(?![a-z0-9])') for k, w in words.items() if len(w) > 3 and w != 'runneradmin']


def finds(data, rules):
    return sorted({(kind, data.count(b'\n', 0, m.start()) + 1) for kind, p in rules for m in re.finditer(p, data)})


def check_file(name, data, rules):
    return ['%s: %s' % (name, kind) for kind in sorted({k for d in (data, data[::2], data[1::2]) for k, _ in finds(d, rules)})]


def check_commits(commits):
    out, rules = [], own() + ALWAYS + TEXT
    for c in commits:
        short = c[:7]
        out += ['commit %s, author or message: %s' % (short, k) for k, _ in finds(git('log', '-1', '--format=%an%n%ae%n%cn%n%ce%n%B', c), rules)]
        for name in git('diff-tree', '--root', '-m', '-r', '-z', '--no-commit-id', '--name-only', '--diff-filter=d', c).split(b'\0'):
            if not name: continue
            shown = name.decode('utf-8', 'replace')
            out += ['commit %s, file name: %s' % (short, k) for k, _ in finds(name, rules)]
            data = git('cat-file', 'blob', c + ':' + shown)
            if b'\0' in data[:8000]: out += ['commit %s, %s' % (short, f) for f in check_file(shown, data, own() + ALWAYS + BINARY)]
            else: out += ['commit %s, %s:%d: %s' % (short, shown, line, k) for k, line in finds(data, rules)]
    return sorted(set(out))


def test():
    bs = b'\\'
    bad = [b'C:' + bs + b'Users' + bs + b'Somebody' + bs + b'x', b'/c/Users/' + b'somebody/x', b'gh' + b'p_' + b'a' * 36, b'jane.doe' + b'@' + b'mail.org']
    good = [b'/c/Users/*/AppData', b'C:' + bs + b'Users' + bs, b'1+x@users.noreply.github.com', b'uses: actions/checkout@3d3c42e5aac5ba805825da76410c181273ba90b1', b'%USERPROFILE%']
    ok = all(finds(b, ALWAYS + TEXT) for b in bad) and not any(finds(g, ALWAYS + TEXT) for g in good)
    wide = ('C:' + '\\Users\\' + 'Somebody').encode('utf-16-le')
    ok = ok and bool(check_file('x', b'\0' + wide, ALWAYS)) and bool(check_file('x', wide, ALWAYS))
    print('ok' if ok else 'FAIL'); return not ok


def main(args):
    if args[:1] == ['--test']: return test()
    if args[:1] == ['--push']:
        commits = []
        for line in sys.stdin:                                  # local ref, its commit, remote ref, its commit
            new = line.split()[1]
            if set(new) != {'0'}: commits += git('rev-list', new, '--not', '--remotes').decode().split()
        found = check_commits(dict.fromkeys(commits))
    elif args[:1] == ['--since']:
        found = check_commits(git('rev-list', args[1] + '..HEAD').decode().split())
    elif args: found = [f for a in args for f in check_file(a, open(a, 'rb').read(), own() + ALWAYS + BINARY)]
    else: sys.exit(__doc__)
    if found: print('Personal data found, nothing was sent:\n  ' + '\n  '.join(found), file=sys.stderr)
    return bool(found)


if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
