"""Legende 1.2.1 - writes dist/translation.template.json: every English text built into LegendeCore.dll
(F1 menu, the Book of Legend's rows and settings, notifications), for translation.json (native/src/Translate.cpp).

Usage: python -I tools/make_translation_template.py [project dir]
Texts are collected from Tr("...") calls and from the text-like literals of the menu and book sources.
Values are empty: an empty value keeps the English text.
"""
import json
import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'native', 'src')
UI_FILES = ['Menu.cpp', 'MenuLegende.cpp', 'Prisma.cpp']        # every text-like literal counts here
EXTRA = [os.path.join(ROOT, 'core', 'include', 'Legende', 'Econ.h')]  # tier, guard and trade event names
LIT = re.compile(r'"((?:[^"\\]|\\.)*)"')
TR = re.compile(r'\bTrF?\("((?:[^"\\]|\\.)*)"\s*[,)]')  # Tr("...") and TrF("...", args)
SKIP_LINE = re.compile(r'#include|spdlog::|GetValue|SetValue|GetBoolValue|SetBoolValue|GetLongValue|SetLongValue|'
                       r'GetDoubleValue|SetDoubleValue|LookupForm|UiInvoke|GetMenuFrameworkFunction|SetSection|'
                       r'BeginTable|PushID|static_assert|\.esp"|Data/|\.json"|\.ini"')


def unescape(s):
    return json.loads('"' + s + '"')


def text_like(s):
    if not re.search(r'[A-Za-z]{2,}', s):
        return False
    if re.fullmatch(r'[a-z0-9_:./#-]+', s):       # ids, actions, keys
        return False
    if re.fullmatch(r'[A-Za-z]+[A-Z][A-Za-z]*', s) and ' ' not in s:  # CamelCase ini keys (VampireWerewolf)
        return False
    if s.startswith('##') or s.startswith('lgd_'):
        return False
    return True


def collect():
    seen, out = set(), []

    def add(s, where):
        if s and s not in seen:
            seen.add(s)
            out.append((s, where))

    files = sorted(f for f in os.listdir(SRC) if f.endswith('.cpp')) + ['ui/ImGuiTr.h']
    for f in files:
        path = os.path.join(SRC, f)
        if not os.path.isfile(path):
            continue
        for n, line in enumerate(open(path, encoding='utf-8'), 1):
            if line.lstrip().startswith('//'):
                continue
            for m in TR.finditer(line):
                add(unescape(m.group(1)), f)
            if 'TRWORDS' in line:  # level words (lower case, would look like ids)
                for m in LIT.finditer(line.split('//')[0]):
                    add(unescape(m.group(1)), f)
                continue
            if f in UI_FILES and not SKIP_LINE.search(line):
                code = line.split('//')[0] if '"' not in line.split('//')[-1] else line
                for m in LIT.finditer(code):
                    s = unescape(m.group(1))
                    if text_like(s):
                        add(s, f)
    # Papyrus notifications (1.3.0): Note("...") in source/*.psc
    psc = os.path.join(ROOT, 'source')
    for f in sorted(os.listdir(psc)):
        if f.endswith('.psc'):
            for line in open(os.path.join(psc, f), encoding='utf-8'):
                for m in re.finditer(r'\bNote\("((?:[^"\\]|\\.)*)"', line):
                    add(m.group(1), f)
    for path in EXTRA:
        for line in open(path, encoding='utf-8'):
            if line.lstrip().startswith('//'):
                continue
            for m in LIT.finditer(line):
                s = unescape(m.group(1))
                if text_like(s):
                    add(s, os.path.basename(path))
    return out


def main():
    texts = collect()
    tpl = {
        "_readme": "Legende translation of the texts inside LegendeCore.dll and its scripts (F1 menu, Book of Legend rows "
                   "and settings, notifications). Two ways: (1) as before, save it as Data/SKSE/Plugins/Legende/translation.json "
                   "- this file always wins; (2) with Polyglot - In-Game Translation Framework, save it as "
                   "Data/SKSE/Plugins/Polyglot/Legende/<LANG>.json (GERMAN.json, SPANISH.json, ...) and pick the "
                   "language in the framework's menu; set _name to the language's own name and _by to your name. "
                   "An empty value keeps the English text, so new texts after an update simply stay English. "
                   "Keep every %d, %s, %.1f, %%, {}, {:.0f} ... in the same order, or the line is skipped (see Legende.log). "
                   "Some texts are pieces of a longer line (\" / week\", \"Expand: \"): keep their spaces. "
                   "Texts of quests, titles, letters and remarks are in the other files of data/.",
        "_version": "Legende 1.3.3",
        "_name": "",
        "_by": "",
    }
    for s, _ in texts:
        tpl[s] = ""
    dst = os.path.join(ROOT, 'dist', 'translation.template.json')
    with open(dst, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(tpl, f, ensure_ascii=False, indent=1)
        f.write('\n')
    print(f'{len(texts)} texts -> {dst}')
    # 1.3.4: the same list as "English<TAB>translation" like Polyglot's own GERMAN.txt, for translators (repo only)
    txt = os.path.join(ROOT, 'SKSE', 'Plugins', 'Polyglot', 'Legende', 'TRANSLATION_TEMPLATE.txt')
    head = [
        "# Legende - translation template (" + tpl["_version"] + "), every text of LegendeCore.dll and its scripts:",
        "# F1 menu, Book of Legend, property signs, notifications.",
        "# Each line: English<TAB>your translation. Write your text after the tab; a line left empty stays English.",
        "# Save as <LANGUAGE>.txt (UTF-8), e.g. RUSSIAN.txt, in Data/SKSE/Plugins/Polyglot/Legende/ and pick the",
        "# language in Polyglot's menu. <LANGUAGE>.json in the same form as GERMAN.json works too.",
        "# Keep every %d, %s, %.1f, %%, {}, {:.0f} ... in the same order, or Legende skips the line (see Legende.log).",
        "# Named ones like {0} or {he} may move but must stay; only {male|female} word pairs are translated. Keep",
        "# leading/trailing spaces of pieces like \" / week\" or \"Expand: \". \\n is a line break.",
        "# Check your file: python tools/check_translations.py <your file>",
        "_name\t",
        "_by\t",
    ]
    esc = lambda s: s.replace('\n', '\\n')
    with open(txt, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(head) + '\n')
        for s, _ in texts:
            f.write(esc(s) + '\t\n')
    print(f'{len(texts)} texts -> {txt}')


if __name__ == '__main__':
    main()
