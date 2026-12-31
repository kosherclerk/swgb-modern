"""The documents against the program: links lead somewhere, docs/Settings.md has every setting
with its default, and what the documents write in *italics* as a name in the launcher is one.
usage: check_docs.py"""
import glob
import json
import os
import re
import sys

root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
read = lambda *p: open(os.path.join(root, *p), encoding='utf-8-sig').read()
readmes = sorted(os.path.basename(f) for f in glob.glob(os.path.join(root, 'README.*.md')))      # README.md in other languages
files = ['README.md', *readmes, 'CONTRIBUTING.md', 'SECURITY.md'] + ['docs/' + os.path.basename(f) for f in sorted(glob.glob(os.path.join(root, 'docs', '*.md')))]
bad = []


def plain(text):
    """without code, whose stars and brackets mean something else"""
    return re.sub(r'`[^`\n]*`', '``', re.sub(r'^```.*?^```', '', text, flags=re.M | re.S))


def anchors(name):
    """as GitHub makes them from the headings"""
    text = re.sub(r'^```.*?^```', '', read(name), flags=re.M | re.S)
    return {re.sub(r'[^\w\- ]', '', re.sub(r'\[([^]]*)\]\([^)]*\)', r'\1', h).strip().lower()).replace(' ', '-') for h in re.findall(r'^#+ (.+?)\s*$', text, re.M)}


# ---- links between the documents
for f in files:
    for link in re.findall(r'\]\(([^)\s]+)\)|(?:src|href)="([^"]+)"', plain(read(f))):
        link = link[0] or link[1]
        if re.match(r'\w+:', link) or '../../' in link: continue                # other sites, and GitHub's own pages
        path, _, part = link.partition('#')
        to = os.path.normpath(os.path.join(os.path.dirname(f), path)).replace('\\', '/') if path else f
        if not os.path.exists(os.path.join(root, to)): bad.append('%s: no such file: %s' % (f, link))
        elif part and part not in anchors(to): bad.append('%s: no such heading: %s' % (f, link))

# ---- the README in other languages: the same headings, links, pictures and numbers as the English one
def shape(name):
    text = read(name)
    links = [l for l in re.findall(r'\]\(([^)\s]+)\)|(?:src|href)="([^"]+)"', text) if not re.match(r'#|README', l[0])]
    return dict(headings=re.findall(r'^#+ ', text, re.M), links=links, points=len(re.findall(r'^(?:- |\d\. |\|)', text, re.M)),
                numbers=sorted(re.findall(r'\d+', re.sub(r'\]\([^)]*\)|(?:src|alt)="[^"]*"', '', text))))


for f in readmes:
    for what, there in shape('README.md').items():
        if shape(f)[what] != there: bad.append('%s: other %s than README.md' % (f, what))
    if '](%s)' % f not in read('README.md'): bad.append('README.md: no link to ' + f)

# ---- settings: the file that players get, and the table
have, section = {}, None
for l in read('config', 'SWGBModern.ini').splitlines():
    m = re.match(r'\[(\w+)\]|(\w+)=([^;]*)', l.strip())
    if m and m[1]: section = m[1]
    elif m: have[section, m[2]] = m[3].strip()
told, section = {}, None
for l in read('docs', 'Settings.md').splitlines():
    m = re.match(r'## \[(\w+)\]|\| (`[^|]*) \| ([^|]*) \|', l)
    if m and m[1]: section = m[1]
    elif m:
        keys, values = re.findall('`([^`]+)`', m[2]), re.findall('`([^`]+)`', m[3])
        for i, k in enumerate(keys): told[section, k] = values[i] if i < len(values) else ''
for k in have:
    if k not in told: bad.append('docs/Settings.md: [%s] %s is missing' % k)
    elif told[k] != have[k]: bad.append('docs/Settings.md: [%s] %s is %s, not %s' % (*k, have[k] or 'empty', told[k] or 'empty'))

# ---- log messages: each one in Troubleshooting is written somewhere, word for word
code = ''.join(open(f, encoding='utf-8').read() for e in ('cpp', 'h') for f in glob.glob(os.path.join(root, 'src', '**', '*.' + e), recursive=True))
part = re.search(r'^\| In the log .*?(?=\n\n)', read('docs', 'Troubleshooting.md'), re.M | re.S)
messages = re.findall(r'^\| `([^`]+)` \|', part[0] if part else '', re.M)
if len(messages) < 5: bad.append('docs/Troubleshooting.md: no table of log messages')
for m in messages:
    if m.replace('Unknown', '%s') not in code: bad.append('docs/Troubleshooting.md: nothing logs "%s"' % m)

# ---- names in the launcher; those of other programs, and words that are only stressed
OTHER = {'Window Mode', 'Resolution patch', 'Restore Default Settings', 'Alternative Text Rendering', 'Properties > General > Launch options', 'Run as administrator', 'Start Game'}
english = json.loads(read('src', 'launcher', 'Lang', 'de.json'))
for f in files:
    texts = json.loads(read('src', 'launcher', 'Lang', f.split('.')[1] + '.json')).values() if f in readmes else english
    for name in re.findall(r'(?<![*\w\\])\*(?!\*)([^*\n]+?)(?<!\*)\*(?![*\w])', plain(read(f))):
        if name[0].isupper() and name not in OTHER and not any(t.lower().startswith(name.lower()) or name == t for t in texts): bad.append('%s: not in the launcher: *%s*' % (f, name))

print('\n'.join(bad)); print('%d documents, %d settings, %d problems' % (len(files), len(have), len(bad)))
sys.exit(1 if bad else 0)
