"""Builds Legende's OAR drunk set: ONLY our own config files - no animation is copied or changed.
The clips stay in the original mod "Animated Inebriation" (Nexus 57214, a REQUIREMENT, installed unchanged by the user:
FOMOD option with the loose OAR folder; its plugin Animated Inebriation.esp stays DISABLED).
Our submods point at its folders with OAR's "overrideAnimationsFolder" (resolved relative to OpenAnimationReplacer\\Legende),
and every condition requires a Legende drunk magic effect (keywords LGD_Rausch<n>KW, Legende.esp 0x8D1..0x8D3).
Its own submods (the buggy conditions: everyone drunk, slow motion) are switched off with OAR's own user.json override
files ({"disabled": true}) - an OAR user setting next to the original config.json, which stays untouched.
Usage: python -I tools/build_oar.py <project root> <output OpenAnimationReplacer folder>"""
import json, shutil, sys
from pathlib import Path

root, oar = Path(sys.argv[1]), Path(sys.argv[2])
out = oar / "Legende"
AI = "Animated Inebriation"

KW = {1: "8D1", 2: "8D2", 3: "8D3"}
def drunk(min_level):
    return {"condition": "OR", "requiredVersion": "1.0.0.0", "Conditions": [
        {"condition": "HasMagicEffectWithKeyword", "requiredVersion": "1.0.0.0",
         "Keyword": {"form": {"pluginName": "Legende.esp", "formID": KW[l]}}, "Active effects only": True}
        for l in range(min_level, 4)]}
NOT_CHILD = {"condition": "IsChild", "requiredVersion": "1.0.0.0", "negated": True}
STANDING = {"condition": "IsMovementDirection", "requiredVersion": "1.0.0.0", "Direction": {"value": 0.0}}
SNEAK = {"condition": "IsSneaking", "requiredVersion": "1.0.0.0"}
NOT_SNEAK = dict(SNEAK, negated=True)
FAST = {"condition": "CurrentMovementSpeed", "requiredVersion": "1.0.0.0", "negated": True, "Comparison": "<", "Numeric value": {"value": 175.0}}

SUBMODS = [  # our folder, Animated Inebriation folder, priority offset, min level, extra conditions
    ("Rausch_Idle", "InebriateIdle", 10, 1, [STANDING, NOT_SNEAK]),
    ("Rausch_Gehen", "InebriatedMovement", 20, 2, [NOT_SNEAK]),
    ("Rausch_RueckwaertsLaufen", "PlayerDrunkMovementUpdatedAuxillary", 21, 2, [NOT_SNEAK, FAST]),
    ("Rausch_Schleichen", "DrunksneakMovement", 30, 2, [SNEAK]),
    ("Rausch_SchleichenStehen", "SneakmtIdle", 31, 2, [SNEAK, STANDING]),
]
# every submod folder Animated Inebriation 2.0.9 can install (all FOMOD variants)
AI_SUBMODS = """DrunkSneakmtIdle DrunksneakMovement InebriateIdle InebriatedMovement InebriatedMovementAux MaleDrunkVoiceIdle MaleDrunkVoiceMovement
MaleDrunkVoiceMovementAux1 MaleDrunkVoiceMovementAux2 NPCTavernDMClassicWalkAux NPCTavernDrunkMovementClassicAuxillary NPCTavernDrunkMovementUpdatedAuxillary
NPCTavernIdleClassic NPCTavernIdleMixed NPCTavernIdleUpdated NPCTavernMovementClassic NPCTavernMovementMixed NPCTavernMovementMixedAux1 NPCTavernMovementMixedAux2
NPCTavernMovementUpdated NPCTavernMovementUpdatedAuxillary NpcVomitAnim PlayerDMClassicWalkAux PlayerDrunkIdleClassic PlayerDrunkIdleUpdated PlayerDrunkIdlesMixed
PlayerDrunkMovementClassic PlayerDrunkMovementClassicAuxillary PlayerDrunkMovementMixed PlayerDrunkMovementMixedAux1 PlayerDrunkMovementMixedAux2
PlayerDrunkMovementUpdated PlayerDrunkMovementUpdatedAuxillary RevelersIdle RevelersMovement RevelersMovementAuxillary SneakmtIdle SprintStop Vomit_Idle""".split()

if out.exists():
    shutil.rmtree(out)
out.mkdir(parents=True)
(out / "config.json").write_text(json.dumps({"name": "Legende", "author": "Legende",
    "description": "Rausch - Animationen aus Animated Inebriation (unveraendert, Voraussetzung), greifen nur mit dem Legende-Rauscheffekt"}, indent=2), encoding="utf-8")
for folder, source, prio, lvl, extra in SUBMODS:
    d = out / folder
    d.mkdir()
    (d / "config.json").write_text(json.dumps({"name": f"Legende {folder}", "description": f"nutzt {AI}\\{source}; nur mit Legende-Rauscheffekt",
        "priority": 2140000000 + prio, "interruptible": True, "replaceOnLoop": True,
        "overrideAnimationsFolder": f"..\\{AI}\\{source}",
        "conditions": [drunk(lvl), NOT_CHILD] + extra}, indent=4), encoding="utf-8")
# switch off Animated Inebriation's own submods (OAR user override; the original files are not touched)
for s in AI_SUBMODS:
    u = oar / AI / s / "user.json"
    u.parent.mkdir(parents=True, exist_ok=True)
    u.write_text(json.dumps({"name": s, "description": "von Legende abgeschaltet (Rausch laeuft ueber Legende)", "priority": 0,
        "disabled": True, "conditions": []}, indent=4), encoding="utf-8")
for c in out.rglob("config.json"):
    if c.parent != out and "Legende.esp" not in c.read_text(encoding="utf-8"):
        raise SystemExit(f"OAR config without Legende marker: {c}")
if list(out.rglob("*.hkx")):
    raise SystemExit("OAR: animation files must not be shipped")
print(f"OAR: {len(SUBMODS)} Legende-Rausch submods (no clips shipped, they come from {AI}), {len(AI_SUBMODS)} original submods switched off via user.json")
