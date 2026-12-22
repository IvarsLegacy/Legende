"""Resolves every editor ID that Legende's data and plugin need (races, factions, locations, keywords)
to plugin + local FormID, from the vanilla masters. Skyrim SE does not keep editor IDs of factions/locations
at runtime, so the DLL looks them up through data/forms.json.
Usage: python -I extract_forms.py <DataDir> <project dir>"""
import json, os, re, struct, sys, zlib

MASTERS = ["Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm"]
TYPES = {b'RACE', b'FACT', b'LCTN', b'KYWD', b'CLAS', b'GLOB', b'INGR', b'ALCH', b'QUST', b'MGEF'}

# extra editor IDs used directly by the plugin (roles, sides, hold detection)
EXTRA = """JobInnkeeperFaction JobBardFaction JobMerchantFaction JobJarlFaction JobStewardFaction JobHousecarlFaction
JobCourtWizardFaction JobPriestFaction JobBeggarFaction JobFarmerFaction JobMinerFaction JobApothecaryFaction
JobBlacksmithFaction JobFletcherFaction JobFenceFaction JobCarriageFaction JobInnServer
CWImperialFaction CWSonsFaction ThalmorFaction ThievesGuildFaction DarkBrotherhoodFaction DLC1VampireFaction
DLC1DawnguardFaction SilverHandFaction GuardFaction VigilantOfStendarrFaction CompanionsFaction
CollegeofWinterholdFaction BanditFaction ForswornFaction VampireFaction WarlockFaction NecromancerFaction DraugrFaction SkeletonFaction
PlayerFaction CurrentFollowerFaction LocTypeHold LocTypeCity LocTypeTown LocTypeInn ActorTypeNPC ActorTypeCreature
ActorTypeAnimal ActorTypeUndead ActorTypeDaedra CrimeFactionWhiterun CrimeFactionFalkreath CrimeFactionReach
CrimeFactionHaafingar CrimeFactionHjaalmarch CrimeFactionPale CrimeFactionWinterhold CrimeFactionEastmarch CrimeFactionRift
DLC2CrimeRavenRockFaction DarkElfRace GameDaysPassed FavorJobsBeggarsFaction DLC1HunterFaction WhiterunLocation SolitudeLocation WindhelmLocation RiftenLocation MarkarthLocation Tomato FoodCabbage FoodPotato FoodLeek FoodCarrot C00 C05 TG00 TG02 TG03 TG05 TG07 DB01 DB03 DBSideContract05 MG02 CWSiegeObj DLC1HunterBaseIntro DLC1VQ01MiscObjective DLC1VQElder
MarkarthThalmorFaction WEThalmorFaction MS09NorthwatchFaction DA11AbFortifyHealRate""".split()

def subs(b):
    i = 0
    while i + 6 <= len(b):
        sig = b[i:i+4]; sz = struct.unpack_from('<H', b, i+4)[0]
        yield sig, b[i+6:i+6+sz]; i += 6 + sz

def masters_of(data):
    hsz = struct.unpack_from('<I', data, 4)[0]
    return [v.rstrip(b'\0').decode() for s, v in subs(data[24:24+hsz]) if s == b'MAST']

def scan(path, want, out):
    data = open(path, 'rb').read()
    ms = masters_of(data); me = os.path.basename(path)
    hsz = struct.unpack_from('<I', data, 4)[0]
    pos = 24 + hsz
    while pos < len(data):
        gsz = struct.unpack_from('<I', data, pos+4)[0]
        label = data[pos+8:pos+12]
        if label in TYPES:
            p, end = pos + 24, pos + gsz
            while p < end:
                sig = data[p:p+4]; sz = struct.unpack_from('<I', data, p+4)[0]
                if sig == b'GRUP': p += sz; continue
                flags, fid = struct.unpack_from('<II', data, p+8)
                body = data[p+24:p+24+sz]
                if flags & 0x40000: body = zlib.decompress(body[4:])
                for s, v in subs(body):
                    if s == b'EDID':
                        e = v.rstrip(b'\0').decode('cp1252')
                        if e in want and e not in out:
                            idx = fid >> 24
                            out[e] = {"plugin": ms[idx] if idx < len(ms) else me, "id": f"{fid & 0xFFFFFF:06X}", "type": label.decode()}
                        break
                p += 24 + sz
        pos += gsz

def main():
    data_dir, root = sys.argv[1], sys.argv[2]
    want = set(EXTRA)
    J = lambda n: json.load(open(os.path.join(root, 'data', n), encoding='utf-8'))
    d = J('deeds.json')
    for k in d['kills']:
        for key in ('faction', 'race'):
            want |= set(k['match'].get(key, []))
        if 'keyword' in k['match']: want.add(k['match']['keyword'])
    for t in J('topics.json')['topics'].values():
        want |= set(t.get('factionStance', {}))
    for h in J('world.json')['holds'].values():
        want.add(h['locationEdid']); want.add(h['crimeFaction'])
    out = {}
    for m in MASTERS:
        f = os.path.join(data_dir, m)
        if os.path.exists(f): scan(f, want, out)
    missing = sorted(want - set(out))
    json.dump({"version": 1, "forms": dict(sorted(out.items()))}, open(os.path.join(root, 'data', 'forms.json'), 'w'), indent=1)
    print(len(out), 'forms resolved; missing:', missing)

if __name__ == '__main__':
    main()
