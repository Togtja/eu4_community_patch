#!/usr/bin/env python3
"""Dumps an uncompressed EU4 binary save (EU4bin) as text: one key/value per line with its path, tokens as hex ids.

Used to compare two saves (tools/test/menu_roundtrip.sh). Zip saves are unpacked first; the 'gamestate' entry is dumped.
"""
import io
import struct
import sys
import zipfile

SCALARS = {0x000C: ("<i", 4), 0x000D: ("<f", 4), 0x000E: ("<?", 1), 0x0014: ("<I", 4), 0x0167: ("<q", 8),
           0x029C: ("<Q", 8), 0x0790: ("<q", 8)}
STRINGS = (0x000F, 0x0017)


def load(path):
    data = open(path, "rb").read()
    if data[:2] == b"PK":
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            data = z.read("gamestate")
    if data[:6] != b"EU4bin":
        sys.exit(f"{path}: not an EU4bin save")
    return data[6:]


def dump(data, out):
    i, n = 0, len(data)
    path, key, pending = [], None, None
    while i + 2 <= n:
        tok = struct.unpack_from("<H", data, i)[0]
        i += 2
        if tok in SCALARS:
            fmt, size = SCALARS[tok]
            val = repr(struct.unpack_from(fmt, data, i)[0])
            i += size
        elif tok in STRINGS:
            ln = struct.unpack_from("<H", data, i)[0]
            val = repr(data[i + 2:i + 2 + ln])
            i += 2 + ln
        elif tok == 0x0001:  # =
            key, pending = pending, None
            continue
        elif tok == 0x0003:  # {
            path.append(key if key is not None else "[]")
            key = None
            continue
        elif tok == 0x0004:  # }
            if pending is not None:
                out.write("/".join(map(str, path)) + " : " + pending + "\n")
                pending = None
            if path:
                path.pop()
            key = None
            continue
        else:
            val = f"#{tok:04x}"
        if key is not None:
            out.write("/".join(map(str, path)) + "/" + key + " = " + val + "\n")
            key = None
        else:
            if pending is not None:
                out.write("/".join(map(str, path)) + " : " + pending + "\n")
            pending = val
    if pending is not None:
        out.write("/".join(map(str, path)) + " : " + pending + "\n")


if __name__ == "__main__":
    dump(load(sys.argv[1]), sys.stdout)
