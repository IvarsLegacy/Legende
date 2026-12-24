"""Validates all Legende data files. Usage: python -I validate_data.py <project dir>. Exit code 1 on errors."""
import json, os, sys

root = sys.argv[1]
D = lambda n: json.load(open(os.path.join(root, 'data', n), encoding='utf-8'))
err = []
world = D('world.json'); holds = set(world['holds'])
topics = D('topics.json')['topics']
AXES = {'fame', 'aedric', 'daedric', 'law', 'crime', 'dependability', 'ambition'}
VIS = {'public', 'rumor', 'secret'}

def news_ok(where, n, origin_needed=True):
    if n is None: return
    if origin_needed and n.get('origin') not in holds | {'ALL'}: err.append(f'{where}: origin {n.get("origin")}')
    if not 0 <= n.get('brisanz', -1) <= 100: err.append(f'{where}: brisanz')
    if n.get('reach') not in range(5): err.append(f'{where}: reach')
    if n.get('visibility') not in VIS: err.append(f'{where}: visibility')
    if n.get('halfLifeDays', 0) <= 0: err.append(f'{where}: halfLifeDays')

for a, bs in world['adjacent'].items():
    for b in bs:
        if a not in world['adjacent'].get(b, []): err.append(f'world: adjacency {a}-{b} not symmetric')

q = D('quests.json')['quests'] + D('quests_mods.json')['quests']   # vanilla/SR + other mods (tools/build_mod_links.py)
seen = set()
used_topics = set()
for e in q:
    w = 'quest ' + e['edid']
    if e['edid'].lower() in seen: err.append(w + ': duplicate')
    seen.add(e['edid'].lower())
    if not e.get('form') or not e['form'].get('id'): err.append(w + ': no form')
    news_ok(w, e['news'], not e.get('source', '').startswith('mod:'))   # mod quests without origin: where the player is
    used_topics |= set(e['news']['topics'])
    if not e['branches']: err.append(w + ': no branches')
    for b in e['branches']:
        for k in b['axes']:
            if k not in AXES: err.append(f'{w}: axis {k}')

d = D('deeds.json')
for k in d['kills']:
    news_ok('kill ' + k['id'], k['news'], False)
for a in d['acts']:
    news_ok('act ' + a['id'], a['news'], False)

t = D('titles.json')['titles']
ids = [x['id'] for x in t]
if len(ids) != len(set(ids)): err.append('titles: duplicate ids')
for x in t:
    if x['kind'] not in ('earned', 'bought', 'nickname'): err.append('title kind ' + x['id'])
    if x['kind'] == 'bought' and 'price' not in x: err.append('title price ' + x['id'])
    if x['kind'] == 'earned' and 'quest' in x.get('when', {}) and x['when']['quest'].lower() not in seen:
        err.append(f'title {x["id"]}: quest {x["when"]["quest"]} not in quests.json')

for x in t:
    for qq in x.get('when', {}).get('any', {}).get('quest', []):
        if qq.lower() not in seen: err.append(f'title {x["id"]}: quest {qq} not in quests')

# modlinks.json (native/src/ModLinks.cpp): known act, estate type, condition kinds
act_ids = {a['id'] for a in d['acts']}
lids = set()
for l in D('modlinks.json')['links']:
    w = 'modlink ' + l['id']
    if l['id'] in lids: err.append(w + ': duplicate')
    lids.add(l['id'])
    if not l['when'] or set(l['when']) - {'stage', 'item', 'global', 'perk'}: err.append(w + ': when')
    for spec in [l['when'].get('item'), l['when'].get('perk')] + [l['when'].get(k, [None])[0] for k in ('stage', 'global')]:
        if spec is not None and (spec.count('|') != 1 or not spec.split('|')[1]): err.append(w + ': form ' + spec)
    if 'act' in l and l['act'] not in act_ids: err.append(w + ': act ' + l['act'])
    if 'estate' in l and l['estate'] not in ('house', 'shop', 'inn', 'farm', 'mine', 'special'): err.append(w + ': estate')
    if 'hold' in l and l['hold'] not in holds: err.append(w + ': hold ' + l['hold'])

for tp, v in topics.items():
    for h in v.get('holdRelevance', {}):
        if h != '*' and h not in holds: err.append(f'topic {tp}: hold {h}')


# gestures: every animation event must exist in a vanilla IDLE record (docs/idles_vanilla.tsv, EspBuilder --idles)
sr = D('srstats.json')
forms = D('forms.json')['forms']
ids = set()
for r in sr['rules']:
    w = 'srstats ' + r.get('id', '?')
    if r.get('id') in ids: err.append(w + ': duplicate id')
    ids.add(r.get('id'))
    if r.get('axis') not in AXES: err.append(f'{w}: axis {r.get("axis")}')
    terms = ([r['stat']] if 'stat' in r else []) + list(r.get('terms', {}))
    if not terms: err.append(w + ': no stat')
    for term in terms:
        if not (term.startswith('game:') or term.startswith('skill:') or term.startswith('race:')): err.append(f'{w}: stat {term} (game:/skill:/race:)')
    if not r.get('nom', 1) or not r.get('div', 1): err.append(w + ': divides by 0')
for k in sr.get('axisMult', {}):
    if k not in AXES: err.append('srstats axisMult: ' + k)
for f in sr.get('thalmor', {}).get('factions', []):
    if f not in forms: err.append('srstats thalmor faction not in forms.json: ' + f)
for e in q:
    for b in e['branches']:
        for f in b.get('flags', []):
            if ':' in f and not f.split(':', 1)[1].lstrip('-').isdigit(): err.append(f'quest {e["edid"]}: flag {f}')

g = json.load(open(os.path.join(root, 'data', 'gestures.json'), encoding='utf-8'))
idle_tsv = os.path.join(root, 'docs', 'idles_vanilla.tsv')
events = set()
if os.path.exists(idle_tsv):
    for line in open(idle_tsv, encoding='utf-8', errors='replace'):
        c = line.rstrip('\n').split('\t')
        # only human idles: 21.12. idleHandTwist / idleLookAround were Hagraven-only (never played on people)
        if len(c) > 4 and c[3] and ('character' in c[4].lower() or not c[4]): events.add(c[3].lower())
behaviors = ['Admire', 'FanFollow', 'ChildFollow', 'Curious', 'Whisper', 'Mock', 'Contempt', 'ThrowRotten', 'Fear', 'StepAside',
             'Suspicion', 'Hostile', 'Mob', 'Worry', 'Bow', 'Kneel', 'Wave', 'Salute', 'Pray', 'Beg', 'Bless']
n_g = 0
def check_items(where, items):
    global n_g
    for it in items:
        n_g += 1
        ev = it.get('ev', '')
        if it.get('needsFile'): continue  # optional mod animation, checked in game by file presence
        if events and ev.lower() not in events and ev not in ('OffsetStop', 'IdleForceDefaultState', 'IdleChairExitStart'):
            err.append(f'gesture {where}: event {ev} is no vanilla idle event')
for b, s in g['behaviors'].items():
    if b not in behaviors: err.append('gestures: unknown behavior ' + b)
    for k in ('start', 'repeat', 'stop'): check_items(f'{b}.{k}', s.get(k, []))
for lvl, items in g.get('passing', {}).items():
    if isinstance(items, list): check_items('passing.' + lvl, items)
for kind, items in g.get('seated', {}).items():
    if isinstance(items, list): check_items('seated.' + kind, items)
for b in behaviors:
    if b not in g['behaviors']: err.append('gestures: no entry for ' + b)

print(f'{len(q)} quests, {len(d["kills"])} kill rules, {len(sr["rules"])} SR stat rules, {len(d["acts"])} acts, {len(t)} titles, {len(used_topics)} topics used ({len(used_topics & set(topics))} with special rules), {n_g} gestures')
if err:
    print('ERRORS:'); [print(' -', e) for e in err]; sys.exit(1)
print('OK')
