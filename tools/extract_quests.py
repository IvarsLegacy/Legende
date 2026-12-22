"""Reads QUST records (EditorID -> FormID) from the vanilla masters.
Usage: python -I extract_quests.py <DataDir> <out.json>"""
import struct, zlib, json, sys, os

MASTERS = ["Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm"]

def subs(b):
    i, n = 0, len(b)
    while i + 6 <= n:
        sig = b[i:i+4]; sz = struct.unpack_from('<H', b, i+4)[0]
        yield sig, b[i+6:i+6+sz]
        i += 6 + sz

def quests(path):
    data = open(path, 'rb').read()
    # header record
    hsz = struct.unpack_from('<I', data, 4)[0]
    pos = 24 + hsz
    out = {}
    while pos < len(data):
        sig = data[pos:pos+4]; gsz = struct.unpack_from('<I', data, pos+4)[0]
        label = data[pos+8:pos+12]
        if sig == b'GRUP' and label == b'QUST':
            p, end = pos + 24, pos + gsz
            while p < end:
                rsig = data[p:p+4]; dsz = struct.unpack_from('<I', data, p+4)[0]
                if rsig == b'GRUP':
                    p += dsz; continue
                flags, fid = struct.unpack_from('<II', data, p+8)
                body = data[p+24:p+24+dsz]
                if flags & 0x40000:
                    body = zlib.decompress(body[4:])
                edid = None
                for s, v in subs(body):
                    if s == b'EDID':
                        edid = v.rstrip(b'\0').decode('cp1252'); break
                if edid:
                    out[edid] = fid
                p += 24 + dsz
        pos += gsz
    return out

def main():
    data_dir, out = sys.argv[1], sys.argv[2]
    result = {}
    for m in MASTERS:
        f = os.path.join(data_dir, m)
        if not os.path.exists(f):
            continue
        for edid, fid in quests(f).items():
            # FormID in file: high byte = master index within that file's own master list;
            # we store the local id + plugin of origin (the record's defining file is resolved by first sight).
            local = fid & 0xFFFFFF
            if edid not in result:
                result[edid] = {"plugin": m if (fid >> 24) == mastercount(f) else None, "id": f"{local:06X}", "raw": f"{fid:08X}", "seenIn": m}
    # resolve plugin by master list order
    for edid, r in result.items():
        if r["plugin"] is None:
            r["plugin"] = resolve(os.path.join(data_dir, r["seenIn"]), int(r["raw"], 16) >> 24)
    json.dump(result, open(out, 'w', encoding='utf-8'), indent=0, sort_keys=True)
    print(len(result), "quests")

def masters(path):
    data = open(path, 'rb').read(200000)
    hsz = struct.unpack_from('<I', data, 4)[0]
    return [v.rstrip(b'\0').decode() for s, v in subs(data[24:24+hsz]) if s == b'MAST']

def mastercount(path):
    return len(masters(path))

def resolve(path, idx):
    ms = masters(path)
    return ms[idx] if idx < len(ms) else os.path.basename(path)

if __name__ == '__main__':
    main()
