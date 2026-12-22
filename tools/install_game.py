"""Install / uninstall Legende into the real game for in-game tests (no Vortex).

  python -I tools/install_game.py install     copy build/Legende into Data, switch plugins
  python -I tools/install_game.py uninstall   undo exactly what install did (from the manifest)
  python -I tools/install_game.py status

Install, in order:
  - stops if SkyrimSE / skse64_loader / CreationKit is running
  - backs up plugins.txt and writes a manifest of every file it copies or moves (install/manifest.json)
  - disables the mods Legende replaces: ETHOS.esp (+ moves ETHOS.dll/.pdb aside),
    RE_RealEstate_Core.esp, RE_RealEstate.esp, Real Estate USSEP.esp
    (Skyrim Reputation, SR Improved and Tamriel Renown are not installed in this game)
  - copies build/Legende/* into Data (an existing file is backed up first), enables the Legende plugins at the end
ETHOS meshes stay: Legende uses meshes/ETHOS/aura. Vortex is not touched. A later Vortex deploy may rewrite plugins.txt.
"""
import json, os, shutil, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "Legende")
STATE = os.path.join(ROOT, "install")
MANIFEST = os.path.join(STATE, "manifest.json")
GAME = r"C:\Steam\steamapps\common\Skyrim Special Edition"
DATA = os.path.join(GAME, "Data")
PLUGINS = os.path.join(os.environ["LOCALAPPDATA"], "Skyrim Special Edition", "plugins.txt")
REPLACED = ["ETHOS.esp", "RE_RealEstate_Core.esp", "RE_RealEstate.esp", "Real Estate USSEP.esp"]
ASIDE = [os.path.join("SKSE", "Plugins", "ETHOS.dll"), os.path.join("SKSE", "Plugins", "ETHOS.pdb")]
OURS = ["Legende.esp", "LegendeWelt.esp", "LegendeStimmen.esp", "LegendeStimmen2.esp", "LegendeStimmen3.esp",
        "LegendeStimmen4.esp", "LegendeStimmen5.esp"]


def running():
    out = subprocess.run(["tasklist", "/FO", "CSV", "/NH"], capture_output=True, text=True).stdout.lower()
    return [n for n in ("skyrimse.exe", "skse64_loader.exe", "creationkit.exe") if f'"{n}"' in out]


def read_plugins():
    with open(PLUGINS, encoding="utf-8-sig") as f:
        return f.read().splitlines()


def write_plugins(lines):
    with open(PLUGINS, "w", encoding="utf-8", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")


def install():
    if os.path.exists(MANIFEST):
        sys.exit("already installed (install/manifest.json exists) - run uninstall first, or 'update' to recopy files")
    os.makedirs(STATE, exist_ok=True)
    stamp = time.strftime("%Y%m%d-%H%M%S")
    shutil.copy2(PLUGINS, os.path.join(STATE, f"plugins-before-{stamp}.txt"))
    man = {"stamp": stamp, "copied": [], "replaced": [], "moved": [], "disabled": [], "added": []}
    backup = os.path.join(STATE, f"backup-{stamp}")
    # mods Legende replaces
    for rel in ASIDE:
        src = os.path.join(DATA, rel)
        if os.path.exists(src):
            dst = os.path.join(backup, "aside", rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.move(src, dst)
            man["moved"].append(rel)
    lines = read_plugins()
    low = {r.lower() for r in REPLACED}
    for i, l in enumerate(lines):
        if l.startswith("*") and l[1:].lower() in low:
            lines[i] = l[1:]
            man["disabled"].append(l[1:])
    # our files
    for d, _, files in os.walk(BUILD):
        for fn in files:
            src = os.path.join(d, fn)
            rel = os.path.relpath(src, BUILD)
            if rel in ("Legende - README.txt", "Legende - LICENSE.txt"): continue  # package docs, not game files
            if rel.split(os.sep)[0].lower() == "source":
                continue  # Papyrus sources are not needed in the game
            dst = os.path.join(DATA, rel)
            if os.path.exists(dst):
                keep = os.path.join(backup, "data", rel)
                os.makedirs(os.path.dirname(keep), exist_ok=True)
                shutil.copy2(dst, keep)
                man["replaced"].append(rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
            man["copied"].append(rel)
    names = {l.lstrip("*").lower() for l in lines}
    for p in OURS:
        if p.lower() in names:
            lines = [("*" + p) if l.lstrip("*").lower() == p.lower() else l for l in lines]
        else:
            lines.append("*" + p)
            man["added"].append(p)
    write_plugins(lines)
    man["backup"] = backup
    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump(man, f, indent=1)
    print(f"installed: {len(man['copied'])} files ({len(man['replaced'])} overwritten, backed up), "
          f"disabled {man['disabled']}, moved aside {man['moved']}, plugins added {man['added']}")


def update():
    """recopy build/Legende over an existing install (after a fix)"""
    man = json.load(open(MANIFEST, encoding="utf-8"))
    n = 0
    for d, _, files in os.walk(BUILD):
        for fn in files:
            src = os.path.join(d, fn)
            rel = os.path.relpath(src, BUILD)
            if rel in ("Legende - README.txt", "Legende - LICENSE.txt"): continue  # package docs, not game files
            if rel.split(os.sep)[0].lower() == "source":
                continue
            dst = os.path.join(DATA, rel)
            if rel not in man["copied"]:
                if os.path.exists(dst):
                    keep = os.path.join(man["backup"], "data", rel)
                    os.makedirs(os.path.dirname(keep), exist_ok=True)
                    shutil.copy2(dst, keep)
                    man["replaced"].append(rel)
                man["copied"].append(rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
            n += 1
    json.dump(man, open(MANIFEST, "w", encoding="utf-8"), indent=1)
    print(f"updated {n} files")


def uninstall():
    man = json.load(open(MANIFEST, encoding="utf-8"))
    backup = man["backup"]
    for rel in man["copied"]:
        p = os.path.join(DATA, rel)
        if os.path.exists(p):
            os.remove(p)
    for rel in man["replaced"]:
        shutil.copy2(os.path.join(backup, "data", rel), os.path.join(DATA, rel))
    for rel in man["moved"]:
        shutil.move(os.path.join(backup, "aside", rel), os.path.join(DATA, rel))
    lines = read_plugins()
    added = {p.lower() for p in man["added"]}
    dis = {p.lower() for p in man["disabled"]}
    out = []
    for l in lines:
        n = l.lstrip("*").lower()
        if n in added:
            continue
        if n in dis:
            l = "*" + l.lstrip("*")
        if n in {p.lower() for p in OURS}:
            l = l.lstrip("*")
        out.append(l)
    write_plugins(out)
    os.rename(MANIFEST, MANIFEST + f".undone-{time.strftime('%Y%m%d-%H%M%S')}")
    print("uninstalled; plugins.txt and moved files restored")


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "status"
    if cmd == "status":
        print("installed" if os.path.exists(MANIFEST) else "not installed", "| running:", running() or "nothing")
        sys.exit(0)
    r = running()
    if r:
        sys.exit(f"stop: {r} running - Data changes only with the game and CK closed")
    {"install": install, "update": update, "uninstall": uninstall}[cmd]()
