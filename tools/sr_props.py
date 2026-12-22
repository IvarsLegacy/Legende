"""Reads the VMAD script properties of Skyrim Reputation's scorer quests from its ESP,
so property names like 'SindingDead' or 'C03' resolve to real FormIDs.
Usage: python -I sr_props.py <SkyrimReputation_SSE.esp> <out.json>"""
import struct, zlib, json, sys

def subs(b):
    i = 0
    while i + 6 <= len(b):
        sig = b[i:i+4]; sz = struct.unpack_from('<H', b, i+4)[0]
        yield sig, b[i+6:i+6+sz]; i += 6 + sz

def wstr(b, p):
    n = struct.unpack_from('<H', b, p)[0]
    return b[p+2:p+2+n].decode('cp1252'), p + 2 + n

def parse_vmad(b):
    ver, objfmt, count = struct.unpack_from('<hhH', b, 0)
    p, scripts = 6, []
    for _ in range(count):
        name, p = wstr(b, p)
        p += 1  # status
        pc = struct.unpack_from('<H', b, p)[0]; p += 2
        props = {}
        for _ in range(pc):
            pn, p = wstr(b, p)
            ptype = b[p]; p += 2  # type + status
            val, p = read_val(b, p, ptype, objfmt)
            props[pn] = val
        scripts.append((name, props))
    return scripts

def read_val(b, p, t, objfmt):
    if t == 1:
        if objfmt == 1:
            fid, alias, _ = struct.unpack_from('<IhH', b, p)
        else:
            _, alias, fid = struct.unpack_from('<HhI', b, p)
        return {"fid": fid, "alias": alias}, p + 8
    if t == 2: return wstr(b, p)
    if t == 3: return struct.unpack_from('<i', b, p)[0], p + 4
    if t == 4: return struct.unpack_from('<f', b, p)[0], p + 4
    if t == 5: return bool(b[p]), p + 1
    if t in (11, 12, 13, 14, 15):
        n = struct.unpack_from('<I', b, p)[0]; p += 4; out = []
        for _ in range(n):
            v, p = read_val(b, p, t - 10, objfmt); out.append(v)
        return out, p
    raise ValueError(f"prop type {t}")

def main():
    data = open(sys.argv[1], 'rb').read()
    hsz = struct.unpack_from('<I', data, 4)[0]
    masters = [v.rstrip(b'\0').decode() for s, v in subs(data[24:24+hsz]) if s == b'MAST']
    res = {}
    def walk(p, end):
        while p < end:
            sig = data[p:p+4]; sz = struct.unpack_from('<I', data, p+4)[0]
            if sig == b'GRUP':
                walk(p + 24, p + sz); p += sz; continue
            flags, fid = struct.unpack_from('<II', data, p+8)
            body = data[p+24:p+24+sz]
            if flags & 0x40000: body = zlib.decompress(body[4:])
            if sig == b'QUST':
                for s, v in subs(body):
                    if s == b'VMAD':
                        try:
                            for name, props in parse_vmad(v):
                                if name.lower().startswith('sr_rqc_scr_'):
                                    out = {}
                                    for k, val in props.items():
                                        if isinstance(val, dict) and val["fid"]:
                                            f = val["fid"]; idx = f >> 24
                                            out[k] = {"plugin": masters[idx] if idx < len(masters) else "SkyrimReputation_SSE.esp", "id": f"{f & 0xFFFFFF:06X}"}
                                    res[name.lower()] = out
                        except Exception as e:
                            print('vmad fail', hex(fid), e)
            p += 24 + sz
    walk(24 + hsz, len(data))
    json.dump(res, open(sys.argv[2], 'w'), indent=1, sort_keys=True)
    print(len(res), 'scorer scripts with properties; masters', masters)

if __name__ == '__main__':
    main()
