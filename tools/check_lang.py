"""The launcher's translations (src/launcher/Lang/*.json): every text of the launcher
has one, with the same values {0} and the same line breaks, and none is left over.
usage: check_lang.py [--list]     the English texts as JSON"""
import glob
import json
import os
import re
import sys
import xml.etree.ElementTree as X

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cstext import texts

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'launcher')
found = {}
for p in glob.glob(os.path.join(root, '*.cs')) + glob.glob(os.path.join(root, 'Core', '*.cs')):
    s = open(p, encoding='utf-8-sig').read()
    for a, b, t, n in texts(s):
        if s[max(0, a - 2):a] in ('T(', 'F('): found[json.loads('"%s"' % t)] = os.path.basename(p)
for e in X.parse(os.path.join(root, 'MainWindow.axaml')).iter():
    kind = e.tag.split('}')[1]
    for name in ('Text', 'Content', 'Header', 'ToolTip.Tip'):
        t = e.get(name)
        if t and '{' not in t and re.search('[A-Za-z]{2}', t): found.setdefault(t, 'MainWindow.axaml')
if '--list' in sys.argv: print(json.dumps(list(found), ensure_ascii=False, indent=0)); sys.exit()
SAME = {'SWGB MODERN', 'SWGB Modern'}
bad = 0
for p in sorted(glob.glob(os.path.join(root, 'Lang', '*.json'))):
    have = json.load(open(p, encoding='utf-8')); lang = os.path.basename(p)
    for t in found:
        if t in have or t in SAME: continue
        bad += 1; print('%s: missing (%s): %s' % (lang, found[t], t[:90]))
    for t, own in have.items():
        values = lambda s: sorted(re.findall(r'\{\d+[^}]*\}', s))
        if t not in found: bad += 1; print('%s: no longer used: %s' % (lang, t[:90]))
        elif values(t) != values(own): bad += 1; print('%s: other values: %s' % (lang, own[:90]))
        elif t.count('\n') != own.count('\n') or t[:1].isspace() != own[:1].isspace(): bad += 1; print('%s: other line breaks or spaces: %s' % (lang, own[:90]))
print('%d texts, %d problems' % (len(found), bad))
sys.exit(1 if bad else 0)
