"""Builds data/quests.json for Legende from:
 - data/vanilla_quests.json (EditorID -> FormID from the masters)
 - data/sr_scorers.json + data/sr_props.json (Skyrim Reputation scoring, parsed)
 - tools/news_authoring.py (our hand-authored news values)
 - Tamriel Renown reference values (copied from its RenownManager.cpp)
Usage: python -I build_quests.py <project dir>"""
import json, os, re, sys

root = sys.argv[1]
sys.path.insert(0, os.path.join(root, 'tools'))
import news_authoring as NA

D = lambda n: os.path.join(root, 'data', n)
van = json.load(open(D('vanilla_quests.json')))
vlow = {k.lower(): k for k in van}
scor = json.load(open(D('sr_scorers.json'), encoding='utf-8'))
props = json.load(open(D('sr_props.json')))

# Tamriel Renown milestone values (fame, infamy, hold, holdDelta) for reference/calibration
TR = {
 "MQ104": (25, 0, "WR", 18), "MQ305": (140, 0, None, 25), "C06": (70, 0, "WR", 22), "MG08": (70, 0, "WI", 25),
 "TG09": (15, 55, "RI", -12), "DB10": (0, 65, None, 0), "DB11": (0, 110, "HA", -22), "DA09": (35, 0, "HA", 12),
 "DA01": (25, 0, "WI", 10), "DA16": (25, 0, "PA", 20), "DA02": (0, 26, None, 0), "DA03": (0, 16, None, 0),
 "DA04": (0, 22, None, 0), "DA05": (0, 22, None, 0), "DA06": (10, 14, None, 0), "DA07": (0, 26, None, 0),
 "DA08": (0, 24, None, 0), "DA10": (0, 30, "RE", -10), "DA11": (0, 32, "RE", -12), "DA13": (0, 20, None, 0),
 "DA14": (8, 14, None, 0), "DA15": (0, 18, None, 0), "DLC1VQ08": (90, 0, None, 12), "DLC2MQ06": (110, 0, "SO", 32),
 "DLC2RR02": (45, 0, "SO", 25),
}

# actor refs SR's script properties don't name (found in Skyrim.esm: NPC SilusVesuius 0240CC, ACHR SilusREF)
KNOWN_REFS = {"SilusVesuius": {"id": "0240CE", "plugin": "Skyrim.esm"}}

def form(edid):
    k = vlow.get(edid.lower())
    if not k: return None
    v = van[k]; return {"plugin": v["plugin"], "id": v["id"], "edid": k}

unparsed = []

def cond(text, script, qedid):
    """Translate a Papyrus condition into machine form."""
    t = text.strip()
    neg = False
    m = re.fullmatch(r'NOT\((.*)\)', t)
    if m: neg, t = True, m.group(1)
    t = t.strip()
    while t.startswith('(') and t.endswith(')') and t.count('(') == t.count(')'):
        inner = t[1:-1]
        if inner.count('(') == inner.count(')'): t = inner.strip()
        else: break
    if '||' in t:
        alts = [cond(x.strip('() '), script, qedid) for x in t.split('||')]
        res = [{"any": [a2 for alt in alts for a2 in alt]}]
        return [{"not": res}] if neg else res
    parts = [p.strip() for p in re.split(r'&&', t)]
    out = []
    for p in parts:
        p = p.strip('() ')
        m = re.fullmatch(r'(\w+)\.IsStageDone\((\d+)', p) or re.fullmatch(r'(\w+)\.IsStageDone\((\d+)\)', p)
        if m:
            out.append({"stageDone": int(m.group(2)), "quest": form(m.group(1)) or m.group(1)}); continue
        m = re.fullmatch(r'(\w+)Dead\s*==\s*(true|false)', p)
        if m:
            name = m.group(1).lower()
            ref = next((v for k, v in props.get(script[:-4], {}).items() if name in k.lower() and k.lower() != qedid.lower()), None)
            ref = ref or KNOWN_REFS.get(m.group(1))
            out.append({"dead": m.group(2) == 'true', "actor": ref or m.group(1)}); continue
        m = re.fullmatch(r'(\w+)\.GetValue\(\)\s*(==|>=)\s*(\d+)', p)
        if m:
            g = {"global": m.group(1), "op": m.group(2), "value": int(m.group(3))}
            pv = props.get(script[:-4], {}).get(m.group(1))
            if pv: g["form"] = pv
            out.append(g); continue
        m = re.fullmatch(r'(\w+)\s*(==|>=)\s*(\w+)', p)
        if m:
            out.append({"var": m.group(1), "op": m.group(2), "value": m.group(3)}); continue
        unparsed.append((script, p)); out.append({"raw": p})
    if neg: out = [{"not": out}]
    return out

quests = []
# NOTE: branches of one quest are evaluated in order; the first branch whose conditions all hold wins.
for s in scor:
    if not s["quests"]: continue
    q0 = s["quests"][0]["edid"]
    a = NA.Q.get(q0, NA.Q.get(next((k for k in NA.Q if k.lower() == q0.lower()), ''), None))
    if a is None:
        continue
    origin, bris, reach, vis, tags, days = a
    branches = []
    for b in s["branches"]:
        conds = []
        for w in b["when"]:
            conds += cond(w, s["script"], q0)
        branches.append({"when": conds, "note": b["note"], "axes": b["deltas"], "flags": b["flags"],
                         "holdFlags": sorted(b["globals"].keys())})
    fm = form(q0)
    if not fm:
        pv = next((v for k, v in props.get(s["script"][:-4], {}).items() if k.lower() == q0.lower()), None)
        if pv: fm = {"plugin": pv["plugin"], "id": pv["id"], "edid": q0}
    if not branches:
        branches = [{"when": [{"completed": True}], "note": "no SR delta; Legende default", "axes": NA.EMPTY_DEFAULTS.get(q0, {}), "flags": [], "holdFlags": []}]
    entry = {"edid": q0, "name": s["quests"][0]["comment"], "form": fm, "source": "SkyrimReputation:" + s["script"],
             "news": {"origin": origin, "brisanz": bris, "reach": reach, "visibility": vis, "topics": tags, "halfLifeDays": days},
             "branches": branches}
    if q0 in TR:
        f, i, h, hd = TR[q0]; entry["tamrielRenown"] = {"fame": f, "infamy": i, "hold": h, "holdDelta": hd}
    quests.append(entry)

for edid, (origin, bris, reach, vis, tags, days, axes) in NA.EXTRA.items():
    quests.append({"edid": edid, "name": edid, "form": form(edid), "source": "Legende",
                   "news": {"origin": origin, "brisanz": bris, "reach": reach, "visibility": vis, "topics": tags, "halfLifeDays": days},
                   "branches": [{"when": [{"completed": True}], "note": "", "axes": axes, "flags": [], "holdFlags": []}]})

missing_form = [q["edid"] for q in quests if not q["form"]]
missing_auth = [s["quests"][0]["edid"] for s in scor if s["quests"] and not any(k.lower() == s["quests"][0]["edid"].lower() for k in NA.Q)]
json.dump({"version": 1, "quests": quests}, open(D('quests.json'), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
print(len(quests), 'quests written; no form:', missing_form, '; not authored:', missing_auth)
print('unparsed conditions:', unparsed)


