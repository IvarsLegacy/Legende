"""Legende - check a translation file against the current English texts.

Usage: python tools/check_translations.py <file.txt|file.json> [...]
       python tools/check_translations.py            (checks every file in SKSE/Plugins/Polyglot/Legende/)

Reports: lines whose placeholders differ (Legende would skip them), texts not translated yet,
texts that are no longer used, a missing _name/_by. Exit code 1 if a placeholder error was found.
The placeholder rule is the same as in native/src/Translate.cpp.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEMPLATE = os.path.join(ROOT, 'dist', 'translation.template.json')
FOLDER = os.path.join(ROOT, 'SKSE', 'Plugins', 'Polyglot', 'Legende')
PH = re.compile(r'%[-+#0]*[0-9*]*(?:\.[0-9*]+)?[a-zA-Z%]|\{[^{}]*\}')  # no space flag: "20 % less" is text


def placeholders(s):
    ordered, named = [], []
    for p in PH.findall(s):
        if p[0] == '{' and '|' in p:
            continue  # {male|female}: words, translated
        if p[0] == '%' or p == '{}' or p.startswith('{:'):
            ordered.append(p)
        else:
            named.append(p)
    if any(p[0] == '{' for p in ordered):
        ordered = [p for p in ordered if p[0] != '%']
    return ordered, sorted(named)


def read(path):
    raw = open(path, 'rb').read()
    text = raw.decode('utf-16') if raw[:2] == b'\xff\xfe' else raw.decode('utf-8-sig')
    if path.lower().endswith('.txt'):
        out = {}
        for line in text.splitlines():
            if not line or line.startswith('#') or '\t' not in line:
                continue
            k, v = line.split('\t', 1)
            out[k.replace('\\n', '\n')] = v.replace('\\n', '\n')
        return out
    return {k: v for k, v in json.loads(text).items() if isinstance(v, str)}


def check(path, english):
    t = read(path)
    bad = []
    for k, v in t.items():
        if k.startswith('_') or not v or v == k:
            continue
        if placeholders(k) != placeholders(v):
            bad.append((k, v))
    todo = [k for k in english if not t.get(k)]
    old = [k for k in t if not k.startswith('_') and k not in english]
    print(f'== {os.path.basename(path)}: {len(t)} lines, _name "{t.get("_name", "")}", _by "{t.get("_by", "")}"')
    if not t.get('_name') or not t.get('_by'):
        print('  _name or _by is empty: set the language name and your name')
    for k, v in bad:
        print(f'  PLACEHOLDERS DIFFER (line skipped in game): "{k}" -> "{v}"')
    print(f'  {len(english) - len(todo)} of {len(english)} texts translated, {len(todo)} stay English')
    for k in todo[:20]:
        print(f'    not translated: "{k}"')
    if len(todo) > 20:
        print(f'    ... and {len(todo) - 20} more')
    for k in old:
        print(f'  no longer used (can go): "{k}"')
    return not bad


def main():
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
    english = [k for k in json.load(open(TEMPLATE, encoding='utf-8')) if not k.startswith('_')]
    files = sys.argv[1:] or sorted(os.path.join(FOLDER, f) for f in os.listdir(FOLDER)
                                   if f.lower().endswith(('.txt', '.json')) and f != 'TRANSLATION_TEMPLATE.txt')
    ok = all([check(f, english) for f in files])
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
