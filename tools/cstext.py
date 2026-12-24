"""Text literals in C# source, for check_lang.py: finds "...", $"..." and joined ones."""
import re


def literal(s, i, inside=None):
    """the literal at i ('"' or '$"'): (end, text with {0}..., number of values);
    inside: gets the places of the values, which may hold texts of their own"""
    inter = s[i] == '$'
    j = i + 1 + inter; out = []; n = 0
    while s[j] != '"':
        c = s[j]
        if c == '\\': out.append(s[j:j + 2]); j += 2; continue
        if inter and c in '{}' and s[j + 1] == c: out.append(c * 2); j += 2; continue
        if inter and c == '{':
            depth, k, form = 0, j + 1, None
            while True:
                d = s[k]
                if d == '"' or s[k:k + 2] == '$"': k = literal(s, k)[0]; continue
                if d in '([{': depth += 1
                elif d in ')]}':
                    if d == '}' and depth == 0: break
                    depth -= 1
                elif d == ':' and depth == 0 and form is None: form = k
                k += 1
            if inside is not None: inside.append((j + 1, k))
            out.append('{%d%s}' % (n, s[form:k] if form else '')); n += 1; j = k + 1; continue
        out.append(c); j += 1
    return j + 1, ''.join(out), n


def texts(s):
    """(start, end, text, values) of every literal; joined ones ("a" + $"b") as one"""
    i, found = 0, []
    while i < len(s):
        if s.startswith('//', i): i = s.find('\n', i) if '\n' in s[i:] else len(s); continue
        if s.startswith('/*', i): i = s.index('*/', i) + 2; continue
        if s[i] == "'":
            m = re.compile(r"'(\\.[^']*|[^'])'").match(s, i); i = m.end() if m else i + 1; continue
        if s.startswith('"""', i): i = s.index('"""', i + 3) + 3; continue
        if s.startswith(('@"', '$@"', '@$"'), i):
            i = s.index('"', i) + 1
            while s[i] != '"' or s[i:i + 2] == '""': i += 2 if s[i:i + 2] == '""' else 1
            i += 1; continue
        if s[i] == '"' or s.startswith('$"', i):
            start, inside = i, []; end, text, n = literal(s, i, inside)
            while m := re.compile(r'\s*\+\s*(?=\$?")').match(s, end):
                e, t, k = literal(s, m.end(), inside)
                t = re.sub(r'(?<!\{)\{(\d+)', lambda x: '{%d' % (int(x[1]) + n), t) if k else t
                end, text, n = e, text + t, n + k
            found.append((start, end, text, n)); i = end
            for a, b in inside: found += [(a + x, a + y, t, k) for x, y, t, k in texts(s[a:b])]
            continue
        i += 1
    return found
