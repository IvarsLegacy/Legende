"""Writes SEQ\\<plugin>.seq for every plugin in a mod folder (usage: python -I make_seq.py <mod folder>).

Skyrim needs this file for quests flagged "Start Game Enabled": without it the quests start, but the engine never
loads their dialogue (the lines of their topics are not there in the game). The Creation Kit writes it with
"Generate SEQ file"; it is just the form ids of those quests, as written in the plugin (uint32 each, little endian).
"""
import struct
import sys
import zlib
from pathlib import Path


def subrecords(d):
    o = 0
    while o + 6 <= len(d):
        t = d[o:o + 4]
        n = struct.unpack_from('<H', d, o + 4)[0]
        yield t, d[o + 6:o + 6 + n]
        o += 6 + n


def start_enabled_quests(path):
    b = path.read_bytes()
    o = 24 + struct.unpack_from('<I', b, 4)[0]
    ids = []
    while o < len(b):
        size, label = struct.unpack_from('<I4s', b, o + 4)
        if label == b'QUST':
            p = o + 24
            while p < o + size:
                rs, flags, fid = struct.unpack_from('<III', b, p + 4)
                if b[p:p + 4] == b'QUST':
                    data = b[p + 24:p + 24 + rs]
                    if flags & 0x40000:
                        data = zlib.decompress(data[4:])
                    for t, v in subrecords(data):
                        if t == b'DNAM' and len(v) >= 2 and struct.unpack_from('<H', v)[0] & 0x1:
                            ids.append(fid)
                    p += 24 + rs
                else:  # a group inside the quest group (none in Skyrim plugins, but skip it cleanly)
                    p += rs
        o += size
    return ids


def main():
    out = Path(sys.argv[1])
    seq = out / 'SEQ'
    for esp in sorted(list(out.glob('*.esp')) + list(out.glob('*.esm')) + list(out.glob('*.esl'))):
        ids = start_enabled_quests(esp)
        target = seq / (esp.stem + '.seq')
        if ids:
            seq.mkdir(exist_ok=True)
            target.write_bytes(b''.join(struct.pack('<I', i) for i in ids))
            print(f'SEQ\\{target.name}: {len(ids)} start game enabled quests')
        elif target.exists():
            target.unlink()


if __name__ == '__main__':
    main()
