"""Parses Skyrim Reputation's sr_rqc_scr_*.psc quest scorers into structured JSON.
Usage: python -I parse_sr_scorers.py <psc source dir> <out.json>
Each scorer becomes: quest properties, and a list of branches (condition text -> deltas, flags, hold globals)."""
import re, json, sys, os, glob

INC = re.compile(r'SR_RQC_QST\.((?:In|De)crement\w+)\s*\(\s*(-?\d*)\s*\)', re.I)
GLOB = re.compile(r'(SR_MCM_Factions_\w+)\.SetValue\(\s*(\d+)\s*\)', re.I)
QPROP = re.compile(r'^\s*Quest\s+Property\s+(\w+)\s+Auto\s*;?\s*(.*)$', re.I | re.M)
APROP = re.compile(r'^\s*(Actor|ObjectReference|ReferenceAlias|GlobalVariable|Bool|Int|Float)\s+Property\s+(\w+)', re.I | re.M)

MAP = {
    'incrementquestfame': 'fame', 'incrementquestaedric': 'aedric', 'incrementquestdaedric': 'daedric',
    'incrementquestlaw': 'law', 'incrementquestcrime': 'crime', 'incrementquestdependability': 'dependability',
    'incrementquestambition': 'ambition',
}

def parse(path):
    src = open(path, encoding='cp1252', errors='replace').read()
    name = os.path.basename(path)
    quests = [{"edid": m.group(1), "comment": m.group(2).strip()} for m in QPROP.finditer(src)]
    props = sorted({m.group(2) for m in APROP.finditer(src)})
    # body of the unchecked state's OnUpdateGameTime
    body = src
    m = re.search(r'Event\s+OnUpdateGameTime\(\)(.*?)EndEvent', src, re.S | re.I)
    if m: body = m.group(1)
    branches, stack, cur = [], [], None
    for raw in body.splitlines():
        line = raw.split(';', 1)
        code, comment = line[0].strip(), (line[1].strip() if len(line) > 1 else '')
        low = code.lower()
        if not code:
            continue
        if re.match(r'(if|elseif)\b', low):
            kw = 'if' if low.startswith('if') else 'elseif'
            cond = re.sub(r'^(if|elseif)\s*', '', code, flags=re.I)
            if kw == 'if':
                stack.append(cond)
            else:
                if stack: stack[-1] = cond
            cur = {"when": list(stack), "note": comment, "deltas": {}, "flags": [], "globals": {}}
            branches.append(cur)
            continue
        if low.startswith('else'):
            if stack: stack[-1] = 'NOT(' + stack[-1] + ')'
            cur = {"when": list(stack), "note": comment, "deltas": {}, "flags": [], "globals": {}}
            branches.append(cur)
            continue
        if low.startswith('endif'):
            if stack: stack.pop()
            cur = None
            continue
        if cur is None:
            continue
        for fn, val in INC.findall(code):
            key = MAP.get(fn.lower())
            n = int(val or 1) * (-1 if fn.lower().startswith('decrement') else 1)
            if key and n > 0:
                cur["deltas"][key] = cur["deltas"].get(key, 0) + n
            elif not key:
                # side counters (ThalmorQuestEnemy ...): "Name" = +1, "Name:n" = +n / -n (Core::CheckQuest)
                name = fn[len('Increment'):]
                cur["flags"].append(name if n == 1 else f'{name}:{n}')
        for g, v in GLOB.findall(code):
            cur["globals"][g] = int(v)
    branches = [b for b in branches if b["deltas"] or b["flags"] or b["globals"]]
    return {"script": name, "quests": quests, "props": props, "branches": branches}

def main():
    src_dir, out = sys.argv[1], sys.argv[2]
    files = sorted(glob.glob(os.path.join(src_dir, 'sr_rqc_scr_*.psc')))
    res = [parse(f) for f in files]
    json.dump(res, open(out, 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
    print(len(res), 'scorers,', sum(len(r['branches']) for r in res), 'branches')

if __name__ == '__main__':
    main()
