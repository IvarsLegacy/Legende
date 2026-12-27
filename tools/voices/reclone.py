"""Legende - new lines for a voice folder whose ElevenLabs voice was deleted (the male voices, after the 23.12. renders).

Makes a temporary instant clone from the folder's own recorded lines (voices/<folder>/wav, Legende's own generated audio),
renders every line that has no recording yet (male_eventoned.render) and deletes the clone again, so it never keeps a slot.

  python -I tools/voices/reclone.py <Folder> [<Folder> ...]     e.g. MaleBrute MaleNord

Needs SSL_CERT_FILE for the CA bundle like the other voice tools. The key comes from herald.key() and is never printed."""
import json, pathlib, sys, urllib.request, uuid

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import herald  # noqa: E402
import male_eventoned  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[2]
SAMPLES = 12  # the longest recordings of the folder


def clone(folder):
    wav = ROOT / "voices" / folder.lower() / "wav"
    files = sorted((f for f in wav.glob("*.wav") if "ChildFollow" not in f.name), key=lambda f: f.stat().st_size, reverse=True)[:SAMPLES]
    if not files:
        raise SystemExit(f"{folder}: no recordings to clone from")
    b = uuid.uuid4().hex
    parts = []
    for name, value in (("name", f"Legende tmp {folder}"), ("description", "temporary clone of Legende's own lines, deleted after rendering")):
        parts.append(f'--{b}\r\nContent-Disposition: form-data; name="{name}"\r\n\r\n{value}\r\n'.encode())
    for f in files:
        parts.append(f'--{b}\r\nContent-Disposition: form-data; name="files"; filename="{f.name}"\r\nContent-Type: audio/wav\r\n\r\n'.encode() + f.read_bytes() + b"\r\n")
    parts.append(f"--{b}--\r\n".encode())
    req = urllib.request.Request("https://api.elevenlabs.io/v1/voices/add", data=b"".join(parts), method="POST",
                                 headers={"xi-api-key": herald.key(), "Content-Type": f"multipart/form-data; boundary={b}", "Accept": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=300) as r:
            return json.loads(r.read())["voice_id"]
    except urllib.error.HTTPError as e:
        raise SystemExit(f"clone {folder}: HTTP {e.code} {e.read().decode('utf-8', 'replace')[:300]}")


def main(folders):
    for folder in folders:
        vid = clone(folder)
        print(folder, "clone made", flush=True)
        try:
            male_eventoned.render(vid, folder)
        finally:
            herald.request("DELETE", f"/v1/voices/{vid}")
            print(folder, "clone deleted", flush=True)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    main(sys.argv[1:])
