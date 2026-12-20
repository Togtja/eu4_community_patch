#!/usr/bin/env python3
"""Look up names and layouts in the eu4.pdb that GOG ships next to the Windows eu4.exe (same build, checked by its id).

  tools/winpdb.py PDB --find 'CWriter::Write\\('   functions and variables whose name matches (regex), with addresses
  tools/winpdb.py PDB --at 0x1416F1490            what is at that address, or the nearest symbol before it
  tools/winpdb.py PDB --type CToken               size, bases, members and virtual functions of that class, with offsets

Several names at one address: the linker merged identical functions, a hook there catches all of them. The PDB only
helps to write src/game/windows/; the patch itself finds everything by pattern. Needs llvm-undname for --find.
"""
import argparse
import bisect
import mmap
import re
import struct
import subprocess
import sys
import uuid
from pathlib import Path

BASE = 0x140000000


class Pdb:
    def __init__(self, path):
        with open(path, "rb") as f:
            self.m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        self.bs, _, _, size, _, dirmap = struct.unpack("<6I", self.m[32:56])
        n = -(-size // self.bs)
        d = self.pages(struct.unpack(f"<{n}I", self.m[dirmap * self.bs : dirmap * self.bs + 4 * n]), size)
        count = struct.unpack_from("<I", d)[0]
        self.sizes = struct.unpack_from(f"<{count}I", d, 4)
        self.blocks, o = [], 4 + 4 * count
        for s in self.sizes:
            n = 0 if s == 0xFFFFFFFF else -(-s // self.bs)
            self.blocks.append(struct.unpack_from(f"<{n}I", d, o))
            o += 4 * n
        self.id = uuid.UUID(bytes_le=self.stream(1)[12:28])

    def pages(self, blocks, size):
        return b"".join(self.m[b * self.bs : (b + 1) * self.bs] for b in blocks)[:size]

    def stream(self, i):
        return self.pages(self.blocks[i], self.sizes[i])


def records(data, start=0):
    o = start
    while o + 4 <= len(data):
        length, kind = struct.unpack_from("<HH", data, o)
        yield kind, data[o + 4 : o + 2 + length]
        o += 2 + length


def cstr(b, o):
    e = b.index(b"\0", o)
    return b[o:e].decode("latin-1"), e + 1


def sections(exe):
    pe = struct.unpack_from("<I", exe, 0x3C)[0]
    n, opt = struct.unpack_from("<H", exe, pe + 6)[0], struct.unpack_from("<H", exe, pe + 20)[0]
    return [struct.unpack_from("<I", exe, pe + 24 + opt + 40 * i + 12)[0] for i in range(n)]


def symbols(pdb, rvas):  # (address, mangled name) of every public symbol
    dbi = pdb.stream(3)
    out = []
    for kind, r in records(pdb.stream(struct.unpack_from("<H", dbi, 20)[0])):
        if kind == 0x110E:  # S_PUB32
            _, off, seg = struct.unpack_from("<IIH", r)
            if 0 < seg <= len(rvas):
                out.append((BASE + rvas[seg - 1] + off, cstr(r, 10)[0]))
    return sorted(out)


def undecorate(names):
    r = subprocess.run(["llvm-undname"], input="\n".join(names) + "\n", capture_output=True, text=True, check=False)
    lines = r.stdout.split("\n")
    out, i = {}, 0
    for n in names:  # prints the name, then its undecorated form (or an error on stderr), then an empty line
        while i < len(lines) and lines[i] != n:
            i += 1
        out[n] = lines[i + 1] if i + 1 < len(lines) and lines[i + 1] else n
        i += 1
    return out


def number(b, o):  # a CodeView numeric leaf
    v = struct.unpack_from("<H", b, o)[0]
    if v < 0x8000:
        return v, o + 2
    fmt = {0x8000: "b", 0x8001: "h", 0x8002: "H", 0x8003: "i", 0x8004: "I", 0x8009: "q", 0x800A: "Q"}[v]
    return struct.unpack_from("<" + fmt, b, o + 2)[0], o + 2 + struct.calcsize(fmt)


class Types:
    SIMPLE = {3: "void", 0x10: "char", 0x20: "uchar", 0x70: "char", 0x71: "wchar_t", 0x68: "int8", 0x69: "uint8",
              0x11: "short", 0x21: "ushort", 0x72: "short", 0x73: "ushort", 0x12: "long", 0x22: "ulong", 0x74: "int",
              0x75: "uint", 0x13: "int64", 0x23: "uint64", 0x76: "int64", 0x77: "uint64", 0x30: "bool", 0x40: "float",
              0x41: "double"}

    def __init__(self, pdb):
        self.d = pdb.stream(2)
        _, header, self.first, last, _ = struct.unpack_from("<5I", self.d)
        self.off, o = [], header
        for _ in range(last - self.first):
            self.off.append(o)
            o += 2 + struct.unpack_from("<H", self.d, o)[0]

    def rec(self, t):
        o = self.off[t - self.first]
        length, kind = struct.unpack_from("<HH", self.d, o)
        return kind, self.d[o + 4 : o + 2 + length]

    def udt(self, t):  # (name, size, fields, forward)
        kind, r = self.rec(t)
        if kind in (0x1504, 0x1505):  # LF_CLASS, LF_STRUCTURE
            _, prop, fields = struct.unpack_from("<HHI", r)
            size, o = number(r, 16)
        elif kind == 0x1506:  # LF_UNION
            _, prop, fields = struct.unpack_from("<HHI", r)
            size, o = number(r, 8)
        else:
            return None
        return cstr(r, o)[0], size, fields, bool(prop & 0x80)

    def name(self, t):
        if t < 0x1000:
            return self.SIMPLE.get(t & 0xFF, hex(t)) + ("*" if t & 0xF00 else "")
        kind, r = self.rec(t)
        if kind == 0x1002:
            return self.name(struct.unpack_from("<I", r)[0]) + ("&" if r[4] >> 5 & 1 else "*")
        if kind == 0x1001:
            return self.name(struct.unpack_from("<I", r)[0])
        if kind == 0x1503:
            return f"{self.name(struct.unpack_from('<I', r)[0])}[{number(r, 8)[0]} bytes]"
        if kind == 0x1507:
            return "enum " + cstr(r, 12)[0]
        if kind == 0x1205:
            return f"bitfield {self.name(struct.unpack_from('<I', r)[0])} {r[4]}@{r[5]}"
        u = self.udt(t)
        return u[0] if u else f"<{kind:#x}>"

    def fields(self, t):
        _, r = self.rec(t)
        o = 0
        while o < len(r):
            if r[o] >= 0xF0:  # padding
                o += 1
                continue
            kind = struct.unpack_from("<H", r, o)[0]
            attr = struct.unpack_from("<H", r, o + 2)[0]
            if kind == 0x1400:  # LF_BCLASS
                off, e = number(r, o + 8)
                yield off, "base", self.name(struct.unpack_from("<I", r, o + 4)[0])
                o = e
            elif kind in (0x1401, 0x1402):  # virtual bases
                _, e = number(r, o + 12)
                _, o = number(r, e)
            elif kind == 0x150D:  # LF_MEMBER
                off, e = number(r, o + 8)
                n, e2 = cstr(r, e)
                yield off, "", f"{self.name(struct.unpack_from('<I', r, o + 4)[0])} {n}"
                o = e2
            elif kind == 0x1409:  # LF_VFUNCTAB
                o += 8
            elif kind == 0x1511:  # LF_ONEMETHOD
                intro = (attr >> 2 & 7) in (4, 6)
                n, e = cstr(r, o + (12 if intro else 8))
                if intro:
                    yield struct.unpack_from("<I", r, o + 8)[0], "virtual", n
                o = e
            elif kind == 0x150F:  # LF_METHOD: overloads
                n, e = cstr(r, o + 8)
                _, ml = self.rec(struct.unpack_from("<I", r, o + 4)[0])
                p = 0
                while p + 8 <= len(ml):
                    intro = (struct.unpack_from("<H", ml, p)[0] >> 2 & 7) in (4, 6)
                    if intro:
                        yield struct.unpack_from("<I", ml, p + 8)[0], "virtual", n
                    p += 12 if intro else 8
                o = e
            elif kind in (0x150E, 0x1510):  # LF_STMEMBER, LF_NESTTYPE
                o = cstr(r, o + 8)[1]
            elif kind == 0x1502:  # LF_ENUMERATE
                _, e = number(r, o + 4)
                o = cstr(r, e)[1]
            elif kind == 0x1404:  # LF_INDEX: the list goes on in another record
                yield from self.fields(struct.unpack_from("<I", r, o + 4)[0])
                o += 8
            else:
                raise ValueError(f"unknown field record {kind:#x}")

    def show(self, wanted):
        key, found = wanted.encode() + b"\0", False
        for i, o in enumerate(self.off):
            length = struct.unpack_from("<H", self.d, o)[0]
            if self.d.find(key, o, o + 2 + length) < 0:
                continue
            u = self.udt(self.first + i)
            if not u or u[0] != wanted or u[3]:
                continue
            found = True
            print(f"{u[0]}: {u[1]:#x} bytes")
            for off, what, text in sorted(self.fields(u[2]), key=lambda f: (f[1] == "virtual", f[0])):
                print(f"  +{off:#06x} {what + ' ' if what else ''}{text}")
        return found


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pdb")
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--find", metavar="REGEX")
    g.add_argument("--at", metavar="ADDRESS", type=lambda s: int(s, 0))
    g.add_argument("--type", metavar="CLASS")
    a = ap.parse_args()
    exe = Path(a.pdb).with_suffix(".exe").read_bytes()
    pdb = Pdb(a.pdb)
    if b"RSDS" + pdb.id.bytes_le not in exe:
        sys.exit(f"{a.pdb} does not belong to the eu4.exe next to it")
    if a.type:
        return 0 if Types(pdb).show(a.type) else sys.exit(f"no class {a.type}")
    syms = symbols(pdb, sections(exe))
    if a.at is not None:
        i = bisect.bisect_right(syms, (a.at, "\x7f")) - 1
        at = syms[i][0]
        for s, plain in undecorate([n for v, n in syms if v == at]).items():
            print(f"{at:#x} +{a.at - at:#x}  {plain}  {s}")
        return 0
    rx = re.compile(a.find)
    words = [] if "|" in a.find else re.findall(r"\w{3,}", a.find)  # a cheap filter before undecorating
    plain = undecorate([n for _, n in syms if all(w in n for w in words)] if words else [n for _, n in syms])
    for addr, n in syms:
        if n in plain and rx.search(plain[n]):
            print(f"{addr:#x}  {plain[n]}  {n}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
