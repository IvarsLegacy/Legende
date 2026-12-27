"""Legende - remarks, title greetings and new lines for the vanilla voice types MaleEvenToned (0x013AD2) and
MaleEvenTonedAccented (0x0EA267), spoken by the ElevenLabs voice "Heartbound maleeventoned" (a designed voice the
user deletes again after this render, 23.12.2026). Same pipeline as herald.py: eleven_v4 mp3 -> 44.1 kHz mono WAV -> xWMA.

  python -I tools/voices/male_eventoned.py cost            lines and characters (no API call)
  python -I tools/voices/male_eventoned.py render <voice>  renders every line not rendered yet
  python -I tools/voices/male_eventoned.py render <voice> <folder>   another voice (23.12.: FemaleNord, FemaleCommoner,
                                                           FemaleCondescending, FemaleCommander; voices/<folder lower case>)

Lines with {he}/{him}/... exist twice, for a male (_m) and a female (_f) player. Lines with {title} or {partner}
are skipped (spoken names change at runtime); the titles get their own greetings instead.
Output: voices/maleeventoned/lines.json (id, text, group, key, gender), wav/<id>.wav, xwm/<id>.xwm."""
import json, pathlib, re, sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import herald  # noqa: E402  (key(), request(), the xWMA encoder path)

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "voices" / "maleeventoned"

MALE = {"he": "he", "his": "his", "him": "him", "He": "He", "His": "His", "man": "man", "lad": "lad"}
FEMALE = {"he": "she", "his": "her", "him": "her", "He": "She", "His": "Her", "man": "woman", "lad": "lass"}

# new lines for what 1.1 added (property, contracts, Shadowmask) and a few more everyday ones
NEW = {
    "property": ["{He} owns half the market, you know.", "That one bought the old house by the gate.",
                 "My landlord, that one. Pays the guards better than the Jarl does.", "Wish I had {his} coin. And {his} nerve."],
    "contract": ["The Jarl's steward sends {him} the hard jobs now.", "Heard {he} cleared that lair for the Jarl. Alone.",
                 "Bronze, silver, gold... {he} does them all.", "The Companions pay {him} in gold now, not just praise."],
    "outlaw": ["The masked outlaw. It was {him} all along!", "I knew there was something about that mask.",
               "So that's the face behind the mask. Huh."],
    "everyday": ["There goes trouble.", "Coin and courage. {He} has both.", "Ever seen {him} fight? I have. Once was enough.",
                 "Stay out of {his} way, friend.", "Heard {he} slew another dragon.", "Well met, traveler. Safe roads to you."],
}

FEAR = ["Gods... that's {the}.", "Keep your head down. It's {the}."]
LAUGH = ["Ha! Look, it's {the}!", "Oi, {plain}! Nice one."]
TONE_LINES = {
    "fearsome": FEAR, "dark": FEAR, "sinister": FEAR,
    "comic": LAUGH, "mocking": LAUGH,
    "shady": ["Psst. That's {the}.", "Watch your purse. It's {the}."],
    "romantic": ["Oh my. It's {the}.", "Look, it's {the}!"],
    "jovial": ["Ha! It's {the}!", "{hail}"],
}
DEFAULT_TONE = ["{hail}", "Look, it's {the}!"]


def fill(text, g):
    return re.sub(r"\{(he|his|him|He|His|man|lad)\}", lambda m: g[m.group(1)], text)


def gendered(text):
    return bool(re.search(r"\{(he|his|him|He|His|man|lad)\}", text))


def lines():
    out = []

    def add(group, key, i, text):
        if "{title}" in text or "{partner}" in text:
            return
        base = f"{group}_{key}_{i}".replace(" ", "")
        if gendered(text):
            out.append({"id": base + "_m", "text": fill(text, MALE), "group": group, "key": key, "gender": "m"})
            out.append({"id": base + "_f", "text": fill(text, FEMALE), "group": group, "key": key, "gender": "f"})
        else:
            out.append({"id": base, "text": text, "group": group, "key": key, "gender": ""})

    r = json.loads((ROOT / "data" / "remarks.json").read_text(encoding="utf-8"))
    for group in ("behavior", "passing", "title", "stories", "dark", "new", "jarl"):  # jarl: 1.3.1 Realmforge  # "new" was NEW below, now in remarks.json
        v = r.get(group)
        items = v.items() if isinstance(v, dict) else [("all", v)] if isinstance(v, list) else []
        for key, texts in items:
            if isinstance(texts, str):
                texts = [texts]
            for i, t in enumerate(texts or [], 1):
                if isinstance(t, str):
                    add(group, key, i, t)
    t = json.loads((ROOT / "data" / "titles.json").read_text(encoding="utf-8"))
    for title in (t["titles"] if isinstance(t, dict) else t):
        names = title["name"].split(" / ")
        for gi, name in enumerate(names):
            gender = "" if len(names) == 1 else ("m" if gi == 0 else "f")
            the = name if name.startswith("the ") else "the " + name
            for i, tpl in enumerate(TONE_LINES.get(title.get("tone", ""), DEFAULT_TONE), 1):
                hail = f"Hail to {name}!" if name.startswith("the ") else f"Hail, {name}!"
                text = tpl.format(the=the, plain=name.removeprefix("the "), hail=hail)
                out.append({"id": f"titlegreet_{title['id']}_{i}" + (f"_{gender}" if gender else ""), "text": text,
                            "group": "titlegreet", "key": title["id"], "gender": gender})
    return out


def render(voice, folder="MaleEvenToned"):
    global OUT
    OUT = ROOT / "voices" / folder.lower()
    raw, wav, xwm = OUT / "_mp3", OUT / "wav", OUT / "xwm"
    for d in (raw, wav, xwm):
        d.mkdir(parents=True, exist_ok=True)
    L = [x for x in lines() if folder == "MaleEvenToned" or x["key"] != "ChildFollow"]  # adults never speak the children's lines
    (OUT / "lines.json").write_text(json.dumps({"voice": voice, "folder": folder,
                                                "lines": L}, indent=1, ensure_ascii=False), encoding="utf-8")
    herald.OUT = wav.parent  # to_xwm writes <OUT>/<stem>.wav and <OUT>/xwm/<stem>.xwm
    done = 0
    for ln in L:
        if (xwm / f"{ln['id']}.xwm").exists():
            continue
        mp3 = herald.request("POST", f"/v1/text-to-speech/{voice}?output_format=mp3_44100_128",
                             {"text": ln["text"], "model_id": "eleven_v4",
                              "voice_settings": {"stability": 0.6, "similarity_boost": 0.8}}, accept="audio/mpeg")
        (raw / f"{ln['id']}.mp3").write_bytes(mp3)
        herald.to_xwm(raw / f"{ln['id']}.mp3", ln["id"])
        (OUT / f"{ln['id']}.wav").replace(wav / f"{ln['id']}.wav")
        done += 1
        if done % 25 == 0:
            print("rendered", done, flush=True)
    print("done", done, "new,", len(L), "lines in all")


# vanilla voice types (Skyrim.esm) per recorded folder
TYPES = {"MaleEvenToned": ["0x013AD2", "0x0EA267"], "FemaleNord": ["0x013AE7"], "FemaleCommoner": ["0x013ADE"],
         "FemaleCondescending": ["0x013AE4"], "FemaleCommander": ["0x013AE3"],
         "FemaleShrill": ["0x013BC3"], "FemaleCoward": ["0x013AE5"], "FemaleElfHaughty": ["0x013AF1"], "FemaleSoldier": ["0x01B560"],
         "MaleNord": ["0x013AE6"],
         "MaleCommoner": ["0x013AD3", "0x0EA266"],
         "MaleYoungEager": ["0x013AD1"],
         "MaleSlyCynical": ["0x013AD5"],
         "MaleBrute": ["0x013ADA"],
         "MaleCondescending": ["0x013AD9"],
         "MaleCommander": ["0x013AD8"],
         "MaleSoldier": ["0x01B55F"],
         "MaleGuard": ["0x0AA8D3"], "FemaleEvenToned": ["0x013ADD"], "FemaleSultry": ["0x013AE0"], "MaleNordCommander": ["0x0E5003"]}


def manifest():
    """data/voices.json from every voices/<folder>/lines.json that has recordings"""
    v = json.loads((ROOT / "data" / "voices.json").read_text(encoding="utf-8"))
    v["voices"] = []
    for folder, types in TYPES.items():
        f = ROOT / "voices" / folder.lower() / "lines.json"
        if f.exists():
            L = json.loads(f.read_text(encoding="utf-8"))["lines"]
            v["voices"].append({"folder": folder, "voiceTypes": types, "lines": {x["id"]: x["text"] for x in L}})
            print(folder, len(L))
    (ROOT / "data" / "voices.json").write_text(json.dumps(v, indent=1, ensure_ascii=False), encoding="utf-8")


if __name__ == "__main__":
    if sys.argv[1:2] == ["manifest"]:
        manifest(); sys.exit()
    if len(sys.argv) > 2 and sys.argv[1] == "render":
        render(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "MaleEvenToned")
    else:
        L = lines()
        print(f"{len(L)} lines, {sum(len(x['text']) for x in L)} characters")
        for x in L[:6] + L[-4:]:
            print(" ", x["id"], "|", x["text"])
