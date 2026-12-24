"""Builds data/quests_mods.json and data/modlinks.json: the mods of the user's load order that count for Legende.
Source of every FormID and stage: docs/Modliste-Kandidaten.md (binary scan of the active plugins, 2026-12-17) and,
for the vanilla gaps, Skyrim.esm / HearthFires.esm read with EspBuilder --qfull / --find.
FormIDs are file-local (ESL: lower 12 bits). A quest or link whose plugin is not loaded never fires.
Run: python -I tools/build_mod_links.py <project root>"""
import json
import os
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else '.'
OUT = lambda n: os.path.join(ROOT, 'data', n)

quests = []


def quest(plugin, fid, edid, name, news, *branches):
    """branches: (stages, axes, flags) - stages: int or list (all done) or ('any', [..])."""
    form = {'plugin': plugin, 'id': fid, 'edid': edid}
    out = []
    for b in branches:
        stages, axes = b[0], b[1]
        flags = b[2] if len(b) > 2 else []
        when = []
        if isinstance(stages, tuple):           # any of these stages: one branch each
            for s in stages[1]:
                out.append({'when': [{'stageDone': s, 'quest': form}], 'note': '', 'axes': axes, 'flags': flags, 'holdFlags': []})
            continue
        for s in (stages if isinstance(stages, list) else [stages]):
            if isinstance(s, str) and s.startswith('!'):
                when.append({'not': [{'stageDone': int(s[1:]), 'quest': form}]})
            else:
                when.append({'stageDone': s, 'quest': form})
        out.append({'when': when, 'note': '', 'axes': axes, 'flags': flags, 'holdFlags': []})
    quests.append({'edid': edid, 'name': name, 'form': form, 'source': 'mod:' + plugin, 'news': news, 'branches': out})


def news(origin, brisanz, topics, reach=1, vis='public', half=90):
    n = {'brisanz': brisanz, 'reach': reach, 'visibility': vis, 'topics': topics, 'halfLifeDays': half}
    if origin:
        n['origin'] = origin
    return n


SK, HF = 'Skyrim.esm', 'HearthFires.esm'
# --- vanilla gaps: radiant bounties and Innocence Lost ------------------------------------------------------------------
# BQ01-04: stage 100 = target dead (Headhunter: stage 35 = taken alive first), 200 = reward collected.
quest(SK, '095125', 'BQ01', 'Bounty: Bandit Leader', news(None, 15, ['bounty', 'adventure'], 0, half=30),
      ([35, 200], {'law': 2, 'dependability': 1}), (200, {'law': 1, 'fame': 1}))
quest(SK, '0BD77F', 'BQ02', 'Bounty: Forsworn', news(None, 15, ['bounty', 'forsworn'], 0, half=30),
      ([35, 200], {'law': 2, 'dependability': 1}, ['ForswornQuestEnemy']), (200, {'law': 1, 'fame': 1}, ['ForswornQuestEnemy']))
quest(SK, '0BD78C', 'BQ03', 'Bounty: Giant', news(None, 20, ['bounty', 'adventure'], 0, half=30), (200, {'fame': 2}))
quest(SK, '0CBA9A', 'BQ04', 'Bounty: Dragon', news(None, 40, ['bounty', 'dragonborn'], 1, half=60), (200, {'fame': 3, 'dependability': 1}))
# DB01: 200 = Grelod dead (contract accepted from Aventus) - murder of a hated woman.
quest(SK, '01EA50', 'DB01', 'Innocence Lost', news(None, 35, ['murder', 'dark_brotherhood'], 1, 'rumor', 120),
      (200, {'crime': 2, 'daedric': 1}))

# --- Undeath ---------------------------------------------------------------------------------------------------------------
UD = 'Undeath.esp'
quest(UD, '26C339', 'NecroQuest02', 'Undeath: Exhuming Power', news(None, 25, ['necromancy', 'grave'], 1, 'rumor', 120),
      (32, {'aedric': 1}), (33, {'daedric': 2, 'crime': 1}))
quest(UD, '26C344', 'NecroQuest03', 'Undeath: Arkay the Enemy', news(None, 50, ['necromancy', 'priest_murder'], 2, 'rumor', 365),
      (30, {'daedric': 5, 'crime': 3}), (35, {'aedric': 3, 'dependability': 1}))
quest(UD, '26C345', 'NecroQuest04', 'Undeath: Infernal Alchemy', news(None, 25, ['necromancy'], 1, 'rumor', 120),
      (35, {'aedric': 2}), (('any', [51, 61]), {'daedric': 3}))
quest(UD, '019EC8', 'NecroLichRitualQuest', 'Undeath: The Path of Transcendance', news('ALL', 80, ['necromancy', 'lich'], 4, 'rumor', 730),
      (100, {'daedric': 10, 'fame': 5, 'ambition': 5}))

# --- smaller quest mods ----------------------------------------------------------------------------------------------------
quest('Riften Expansion.esp', '37F320', 'RTBearheartVampireQuest', 'The Black Bear of the Clan', news('RI', 30, ['vampire'], 1, half=120),
      (50, {'law': 1, 'dependability': 1}), (60, {'aedric': 2, 'dependability': -1}))
quest("Sanguine's Trade - An Economy Mod.esp", '335657', 'ST_Tut02', 'A House of Her Own', news(None, 30, ['brothel', 'wealth'], 1, 'rumor', 180),
      (200, {'ambition': 3, 'crime': 1}))
SQ = 'Sidequests of Skyrim.esp'
for fid, edid in [('000876', 'randomQuestRescue')]:
    quest(SQ, fid, edid, 'Sidequest: Rescue', news(None, 10, ['rescue'], 0, half=20), (100, {'dependability': 1, 'aedric': 1}))

# --- one-off links: houses and businesses of other mods ------------------------------------------------
links = []


def link(id_, when, act=None, estate=None, hold=None, stat=None):
    l = {'id': id_, 'when': when}
    if act: l['act'] = act
    if estate: l['estate'] = estate
    if hold: l['hold'] = hold
    if stat: l['stat'] = stat
    links.append(l)


# vanilla houses (HousePurchase 0A7B33 repeats its only stage for every house, so the key decides; Hjerim key comes from MS11)
for key, hold in [('0A7B37', 'HA'), ('0A7B36', 'RI'), ('094391', 'RE'), ('093B08', 'WR')]:
    link('vanilla_house_' + key, {'item': SK + '|' + key}, 'property_bought', 'house', hold)
link('vanilla_house_hjerim', {'item': SK + '|021679', 'stage': [SK + '|0A7B33', 10]}, 'property_bought', 'house', 'EM')
for deed, hold in [('01579F', 'FK'), ('0157A0', 'HJ'), ('0157A1', 'PA')]:   # Hearthfire: Lakeview, Windstad, Heljarchen
    link('hearthfire_' + deed, {'item': HF + '|' + deed}, 'property_bought', 'house', hold)
# Become Lord of Utgard: six purchase quests, stage 20
UT = 'LC_BecomeLordOfUtgard.esp'
for fid, kind in [('0196C3', 'house'), ('01914F', 'shop'), ('017B2C', 'mine'), ('017B2D', 'shop'), ('0196C2', 'farm'), ('0180FA', 'farm')]:
    link('utgard_' + fid, {'stage': [UT + '|' + fid, 20]}, 'property_bought', kind)
# player homes and businesses of other mods
for id_, when, kind in [
        ('white_river_farm', {'stage': ['White River Farm.esp|0005FC', 100]}, 'farm'),
        ('hjertesten', {'stage': ['dt_hjertesten hall.esp|755AAE', 100]}, 'house'),
        ('drunken_dragon', {'stage': ['DrunkenDragon.esp|000002', 100]}, 'inn'),
        ('golden_hen', {'item': 'SolitudeRestaurant.esp|00AB07'}, 'inn'),
        ('nowhere_bar', {'item': 'TheBar.esp|0A7DE7'}, 'inn'),
        ('my_little_shop', {'item': 'Mylittleshop.esp|024005'}, 'shop'),
        ('booksmith', {'item': 'Thebooksmith.esp|040EDD'}, 'shop'),
        ('peregrine', {'item': 'Peregrine_Highwatch_HFX.esp|180F5C'}, 'house'),
        ('winterhold_restored', {'global': ['Winterhold Restored.esp|339B42', 1]}, 'house'),
        ('leaf_rest', {'item': 'LeafRest OnePiece.esp|069C60'}, 'house'),
        ('travellers_inn', {'item': 'Travellersinn.esp|0007D0'}, 'inn')]:
    link(id_, when, 'property_bought', kind)
# Sanguine's Trade (eigener Mod): opening a venue, more houses through the perks, Vesyra's tutorial
ST = "Sanguine's Trade - An Economy Mod.esp"
link('st_venue', {'global': [ST + '|0D0C73', 1]}, 'brothel_opened', stat={'st_houses': 1})
link('st_home_venue', {'global': [ST + '|0D98CE', 1]}, None, 'special')
for perk, n in [('0F6CA9', 2), ('0F6CB1', 3), ('1A93B9', 4)]:      # Second / Third / Fourth House
    link('st_house_%d' % n, {'perk': ST + '|' + perk}, 'brothel_opened', stat={'st_houses': 1})
link('st_whispered_reputation', {'perk': ST + '|0F6CA8'}, None, stat={'st_whispered': 1})

json.dump({'version': 1, '_doc': 'built by tools/build_mod_links.py from docs/Modliste-Kandidaten.md', 'quests': quests},
          open(OUT('quests_mods.json'), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
# --- acts said in dialogue: an NPC speaks this line (TESTopicInfoEvent) -> act, every time (the act's dailyCap limits) --------
IS = 'Immersive Speechcraft.esp'   # 23.12. Auftrag-Legende-Handel-Test.md; success lines read from the ESP
topics = [
    {'id': 'is_mugging', 'line': IS + '|0012D8', 'act': 'mugging'},       # "Don't hurt me! You win."
    {'id': 'is_beg', 'line': IS + '|008F05', 'act': 'begging'},           # "Okay. Just this once."
    {'id': 'is_gift', 'line': IS + '|008F0D', 'act': 'gift_given'},       # "How can I argue with that?"
    {'id': 'is_provoke', 'line': IS + '|009482', 'act': 'provoking'},     # "This what you want? Huh?"
    {'id': 'is_trick', 'line': IS + '|008F18', 'act': 'trickery'},        # "Hmm?" (boots untied)
    {'id': 'is_bee', 'line': IS + '|008F14', 'act': 'trickery'},          # "Someone do something!" (bee in the armor)
]
json.dump({'version': 1, '_doc': 'built by tools/build_mod_links.py; read by native/src/ModLinks.cpp. when: stage [plugin|id, n], '
                                 'item plugin|id (in the inventory), global [plugin|id, min], perk plugin|id - all must hold; fires once per save. '
                                 'topics: line plugin|INFO id spoken by an NPC -> act in the speaker\'s hold, each time.',
           'links': links, 'topics': topics}, open(OUT('modlinks.json'), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
print('quests_mods: %d quests, modlinks: %d links' % (len(quests), len(links)))
