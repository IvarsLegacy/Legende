"""Copy the transformation assets into Legende's own folders.
  textures\\ethos overlays\\*  -> textures\\Legende\\overlays\\*
  textures\\ETHOS aura\\*      -> textures\\LegendAura\\*
  meshes\\ETHOS\\aura\\*.nif   -> meshes\\Legende\\aura\\*.nif  (texture paths inside patched, same length)
Usage: python -I take_aura_assets.py <vendor\\ETHOS> <package dir>"""
import sys, shutil
from pathlib import Path

src, out = Path(sys.argv[1]), Path(sys.argv[2])
OLD, NEW = b'textures\\ETHOS aura\\', b'textures\\LegendAura\\'
assert len(OLD) == len(NEW)  # sized strings in the nif: same length, no block size changes

shutil.copytree(src / 'textures' / 'ethos overlays', out / 'textures' / 'Legende' / 'overlays', dirs_exist_ok=True)
shutil.copytree(src / 'textures' / 'ETHOS aura', out / 'textures' / 'LegendAura', dirs_exist_ok=True)
dst = out / 'meshes' / 'Legende' / 'aura'
dst.mkdir(parents=True, exist_ok=True)
n = 0
for f in sorted((src / 'meshes' / 'ETHOS' / 'aura').glob('*.nif')):
    d = f.read_bytes()
    k = d.lower().count(OLD.lower())
    d2 = d.replace(OLD, NEW)
    if d2.lower().count(b'ethos'):
        raise SystemExit(f'{f.name}: ETHOS still inside')
    (dst / f.name).write_bytes(d2)
    n += 1
    print(f'{f.name}: {k} texture paths')
print(f'{n} meshes, textures copied')
