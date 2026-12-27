"""Legende - the town herald's voice (ElevenLabs), same pipeline as the Delicious project:
voice design eleven_ttv_v3 -> text to speech eleven_v3 (mp3 44.1 kHz) -> ffmpeg 44.1 kHz mono s16 WAV -> xWMAEncode 192 kbit.

  python -I tools/voices/herald.py design          designs the herald voice once (3 previews, saves preview A as a voice)
  python -I tools/voices/herald.py render [ids..]  renders every line of data/herald.json (or only the given ids)
  python -I tools/voices/herald.py cost            counts the characters a full render needs (no API call)
  python -I tools/voices/herald.py lips            lip files (mouth movement) for every line: voices/herald/lip/<id>.lip (1.3.0)

Output: voices/herald/<id>.wav (master) and voices/herald/xwm/<id>.xwm; EspBuilder copies them under the dialogue names.
API key: ELEVENLABS_API_KEY from the environment, else the .env named by LEGENDE_EL_ENV, else the Delicious project's
voices/.env (the user's own key). The key is never printed."""
import base64, json, os, pathlib, subprocess, sys, urllib.error, urllib.request

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "voices" / "herald"
CFG = OUT / "voice.json"
XWMA = pathlib.Path(r"C:\Steam\steamapps\common\Skyrim Special Edition\Tools\Audio\xWMAEncode.exe")
ENV_DEFAULT = ROOT.parent / "Claude-Delicious-20261208" / "voices" / ".env"

DESCRIPTION = ("A middle-aged Nordic town crier in a medieval fantasy city. Loud, clear, theatrical projecting voice, "
               "slightly gravelly, warm baritone, rolling pace, proud and a bit pompous, used to shouting news across a "
               "crowded market square. Northern European accent.")
PREVIEW = ("Hear ye, hear ye! News from the hold! A dragon has fallen outside the city walls, and the whole market "
           "is talking about it! Gather round, good people, and listen well!")


def key():
    k = os.environ.get("ELEVENLABS_API_KEY")
    if k:
        return k
    env = pathlib.Path(os.environ.get("LEGENDE_EL_ENV", ENV_DEFAULT))
    for line in env.read_text(encoding="utf-8").splitlines():
        if line.strip().startswith("ELEVENLABS_API_KEY="):
            return line.split("=", 1)[1].strip().strip('"').strip("'")
    raise SystemExit("ELEVENLABS_API_KEY not found")


def request(method, path, body=None, accept="application/json"):
    headers = {"xi-api-key": key(), "Accept": accept}
    data = None
    if body is not None:
        data = json.dumps(body).encode("utf-8")
        headers["Content-Type"] = "application/json"
    req = urllib.request.Request("https://api.elevenlabs.io" + path, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=300) as r:
            raw = r.read()
    except urllib.error.HTTPError as e:
        raise SystemExit(f"HTTP {e.code} {path}: {e.read().decode('utf-8', 'replace')[:500]}")
    return json.loads(raw) if accept == "application/json" else raw


def lines():
    h = json.loads((ROOT / "data" / "herald.json").read_text(encoding="utf-8"))
    out = []
    for c in h["categories"] + [h["fallback"]]:
        for i, t in enumerate(c["lines"], 1):
            out.append((f"news_{c['id']}_{i}", t))
    out += [(s["id"], s["text"]) for s in h["shop"]]
    out += [(f"title_{p['title']}", p["text"]) for p in h["proclamations"]]
    return out


def to_xwm(mp3, stem):
    wav = OUT / f"{stem}.wav"
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(mp3), "-af", "apad=pad_dur=0.3", "-ac", "1", "-ar", "44100",
                    "-sample_fmt", "s16", str(wav)], check=True)
    (OUT / "xwm").mkdir(parents=True, exist_ok=True)
    if XWMA.exists():
        subprocess.run([str(XWMA), "-b", "192000", str(wav), str(OUT / "xwm" / f"{stem}.xwm")], check=True, capture_output=True)


LIPGEN = pathlib.Path(r"C:\Steam\steamapps\common\Skyrim Special Edition\Tools\LipGen\LipGenerator\LipGenerator.exe")


def lips():
    """Creation Kit LipGenerator on each master WAV with its spoken text (method of the Booksmith and Delicious projects:
    run on a copy in a plain folder, the exe does not see virtualised app folders). Without .lip files the game plays the
    voice but the mouth stays shut (Nexus report 27.12.). Existing lips are kept."""
    import shutil
    out = OUT / "lip"; out.mkdir(exist_ok=True)
    tmp = pathlib.Path(r"Y:\SkyrimArbeit\Legende\liptmp"); tmp.mkdir(parents=True, exist_ok=True)
    ok = fail = 0
    for stem, text in lines():
        wav, lip = OUT / f"{stem}.wav", out / f"{stem}.lip"
        if lip.exists(): continue
        if not wav.exists(): print("no wav", stem); fail += 1; continue
        for f in tmp.glob("*"): f.unlink()
        shutil.copy(wav, tmp / "line.wav")
        subprocess.run([str(LIPGEN), str(tmp / "line.wav"), text, "-Language:USEnglish"], cwd=tmp, capture_output=True, timeout=180)
        if (tmp / "line.lip").exists() and (tmp / "line.lip").stat().st_size > 0:
            shutil.copy(tmp / "line.lip", lip); ok += 1
        else:
            print("FAILED", stem, flush=True); fail += 1
    shutil.rmtree(tmp, ignore_errors=True)
    print(f"lips made {ok}, failed {fail}, total {len(list(out.glob('*.lip')))}")


def design():
    OUT.mkdir(parents=True, exist_ok=True)
    if CFG.exists():
        raise SystemExit(f"voice already designed: {json.loads(CFG.read_text())['voice_id']} (delete {CFG} to redo)")
    res = request("POST", "/v1/text-to-voice/design", {"voice_description": DESCRIPTION, "model_id": "eleven_ttv_v3",
                  "text": PREVIEW, "auto_generate_text": False, "guidance_scale": 5, "loudness": 0.6})
    for i, p in enumerate(res["previews"], 1):
        (OUT / f"design_{i}.mp3").write_bytes(base64.b64decode(p["audio_base_64"]))
    p = res["previews"][0]
    sv = request("POST", "/v1/text-to-voice", {"voice_name": "Legende Herald", "voice_description": DESCRIPTION,
                 "generated_voice_id": p["generated_voice_id"], "labels": {"project": "Legende", "character": "herald"}})
    CFG.write_text(json.dumps({"voice_id": sv["voice_id"], "description": DESCRIPTION, "stability": 0.5,
                               "previews": [q["generated_voice_id"] for q in res["previews"]]}, indent=1), encoding="utf-8")
    print("herald voice", sv["voice_id"], "- previews in", OUT)


def render(only):
    cfg = json.loads(CFG.read_text(encoding="utf-8"))
    raw = OUT / "_mp3"
    raw.mkdir(parents=True, exist_ok=True)
    for lid, text in lines():
        if only and lid not in only:
            continue
        if not only and (OUT / f"{lid}.wav").exists():
            continue  # already rendered
        mp3 = request("POST", f"/v1/text-to-speech/{cfg['voice_id']}?output_format=mp3_44100_128",
                      {"text": text, "model_id": "eleven_v3",
                       "voice_settings": {"stability": cfg.get("stability", 0.5), "similarity_boost": 0.8}}, accept="audio/mpeg")
        (raw / f"{lid}.mp3").write_bytes(mp3)
        to_xwm(raw / f"{lid}.mp3", lid)
        print("ok", lid)


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "cost"
    if cmd == "design":
        design()
    elif cmd == "lips":
        lips()
    elif cmd == "render":
        render(set(sys.argv[2:]))
    else:
        L = lines()
        print(f"{len(L)} lines, {sum(len(t) for _, t in L)} characters")
