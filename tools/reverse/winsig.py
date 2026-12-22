#!/usr/bin/env python3
"""Find byte patterns in a Windows eu4.exe without starting it.

  tools/reverse/winsig.py EXE "48 8B ?? 05"               every match, as RVA and address
  tools/reverse/winsig.py EXE "E8 ?? ?? ?? ??" --call 1 5  the target of the rel32 at +1 (next instruction at +5)
  tools/reverse/winsig.py EXE --make 0x1419F1690          a pattern for the function at that address: its first
                                                          instructions, with addresses ("call", "jmp", rip-relative) as
                                                          "??", made longer until it matches only there
  tools/reverse/winsig.py EXE --func 0x1419E1CF2          the function that address is in, from the .pdata unwind table
                                                          (start, end); a chained entry is followed to its primary
  tools/reverse/winsig.py EXE --parts 0x1408E9650         every unwind entry (piece) of the function starting there
  tools/reverse/winsig.py EXE --read 0x141C06648          the 8-byte pointer stored at that address (a vtable slot)
  tools/reverse/winsig.py EXE --make-var 0x1402A126D       a VAR row for the rip-relative instruction at that address:
                                                          the pattern from it on, "disp, end" of its operand
  tools/reverse/winsig.py EXE --callers 0x1403570A0       every direct call (E8) or jump (E9) to that address, with the
                                                          function each is in (from the unwind table)
  tools/reverse/winsig.py EXE --check src/game/windows/WindowsSigs.inc [src/game/windows/WindowsSteam.inc]
                                                          each row of the table: must match once; prints the address
                                                          (a later file's rows replace those of the same id)
Patterns are as in WindowsSigs.inc: hex bytes, "??" for any byte. Only executable sections are searched.
"""
import argparse
import re
import struct
import subprocess
import sys

BASE = 0x140000000


def sections(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    count = struct.unpack_from("<H", data, pe + 6)[0]
    first = pe + 24 + struct.unpack_from("<H", data, pe + 20)[0]
    out = []
    for i in range(count):
        s = first + 40 * i
        vsize, rva, rawsize, raw = struct.unpack_from("<IIII", data, s + 8)
        flags = struct.unpack_from("<I", data, s + 36)[0]
        out.append((rva, vsize, raw, rawsize, flags))
    return out


def regex(pattern):
    parts = []
    for tok in pattern.split():
        parts.append(b"." if tok == "??" else re.escape(bytes([int(tok, 16)])))
    return re.compile(b"".join(parts), re.DOTALL)


def find(data, secs, pattern):
    rx = regex(pattern)
    hits = []
    for rva, vsize, raw, rawsize, flags in secs:
        if not flags & 0x20000000:  # IMAGE_SCN_MEM_EXECUTE
            continue
        chunk = data[raw : raw + min(vsize, rawsize)]
        for m in rx.finditer(chunk):  # non-overlapping is fine for unique patterns
            hits.append(rva + m.start())
    return hits


def rel32(data, secs, rva, disp, end):
    for srva, vsize, raw, rawsize, _ in secs:
        if srva <= rva < srva + vsize:
            value = struct.unpack_from("<i", data, raw + rva - srva + disp)[0]
            return rva + end + value
    raise ValueError(hex(rva))


def file_offset(secs, rva):
    for srva, vsize, raw, rawsize, _ in secs:
        if srva <= rva < srva + min(vsize, rawsize):
            return raw + rva - srva
    raise ValueError(f"{BASE + rva:#x} is not in the file")


def instructions(exe, va, count):
    """(bytes, text) of the first count instructions at va."""
    out = subprocess.run(["x86_64-w64-mingw32-objdump", "-d", "--no-addresses", "--show-raw-insn",
                          f"--start-address={va:#x}", f"--stop-address={va + 16 * count:#x}", exe],
                         capture_output=True, text=True, check=True).stdout
    rows = []
    for line in out.splitlines():
        m = re.match(r"^\s*((?:[0-9a-f]{2} )+)\s*(.*)$", line)
        if m:
            raw = bytes(int(b, 16) for b in m.group(1).split())
            if rows and not m.group(2):  # objdump wraps long instructions onto a second line
                rows[-1] = (rows[-1][0] + raw, rows[-1][1])
            else:
                rows.append((raw, m.group(2)))
    return rows[:count]


def masked(raw, text):
    """The instruction as pattern tokens, with what changes between builds as ??."""
    toks = [f"{b:02X}" for b in raw]
    op = text.split()[0] if text else ""
    if "(%rip)" in text:
        imm = 0
        if "$" in text:  # an immediate after the displacement: its size from the encoding's length
            m = re.search(r"\$0x([0-9a-f]+)", text)
            imm = 1 if m and int(m.group(1), 16) < 0x80 and len(raw) <= 8 else 4
            imm = min(imm, len(raw) - 6)
        end = len(raw) - imm
        toks[end - 4 : end] = ["??"] * 4
    elif raw[:1] in (b"\xe8", b"\xe9") and len(raw) == 5:
        toks[1:] = ["??"] * 4
    elif raw[:1] == b"\x0f" and len(raw) == 6 and 0x80 <= raw[1] <= 0x8F:
        toks[2:] = ["??"] * 4
    elif op.startswith("j") and len(raw) == 2:
        toks[1] = "??"
    return toks


def pdata(data, secs):
    """(begin, end, unwind) RVAs of every function, from the exception directory."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    rva, size = struct.unpack_from("<II", data, pe + 24 + 112 + 3 * 8)  # data directory 3: exception
    off = file_offset(secs, rva)
    return [struct.unpack_from("<III", data, off + i) for i in range(0, size, 12)]


def primary(data, secs, begin, unwind):
    """The start of the primary entry a (possibly chained) unwind entry belongs to."""
    for _ in range(32):
        info = file_offset(secs, unwind & ~1)
        if not (data[info] >> 3) & 4:  # UNW_FLAG_CHAININFO
            break
        codes = data[info + 2]
        begin, _, unwind = struct.unpack_from("<III", data, info + 4 + 2 * ((codes + 1) & ~1))
    return begin


def containing(data, secs, rva, table=None):
    """Start and end of the function that rva is in, following chained unwind info to the primary entry."""
    import bisect
    table = table or pdata(data, secs)
    starts = [b for b, _, _ in table]
    i = bisect.bisect_right(starts, rva) - 1
    if i < 0 or not table[i][0] <= rva < table[i][1]:
        return None
    begin, end, unwind = table[i]
    return primary(data, secs, begin, unwind), end


ROW = re.compile(r'^EU4CP_(?:WINDOWS|STEAM)_(FN|CALL|VAR|RVA)\((\w+),\s*"([^"]*)"(?:,\s*(\d+)(?:,\s*(\d+))?)?\)')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("exe")
    ap.add_argument("pattern", nargs="?")
    ap.add_argument("--call", nargs=2, type=int, metavar=("DISP", "END"))
    ap.add_argument("--check", metavar="INC", nargs="+", help="later files' rows replace earlier ones of the same id")
    ap.add_argument("--make", metavar="ADDRESS")
    ap.add_argument("--read", metavar="ADDRESS")
    ap.add_argument("--func", metavar="ADDRESS")
    ap.add_argument("--parts", metavar="ADDRESS")
    ap.add_argument("--callers", metavar="ADDRESS")
    ap.add_argument("--make-var", metavar="ADDRESS")
    a = ap.parse_args()
    data = open(a.exe, "rb").read()
    secs = sections(data)
    if a.make_var:
        va = int(a.make_var, 16)
        rows = instructions(a.exe, va, 40)
        raw, text = rows[0]
        if "(%rip)" not in text:
            sys.exit(f"no rip-relative operand at {va:#x}: {text}")
        toks = masked(raw, text)
        end = len(raw) - sum(1 for t in reversed(toks) if t != "??" and toks.index("??") < len(toks))  # past the operand
        disp = toks.index("??")
        end = disp + 4
        target = rel32(data, secs, va - BASE, disp, end)
        for raw2, text2 in rows[1:]:
            if len(toks) >= 8 and toks[-1] != "??":
                hits = find(data, secs, " ".join(toks))
                if hits == [va - BASE]:
                    print(f'"{" ".join(toks)}", {disp}, {end}   # {BASE + target:#x}')
                    return
            toks += masked(raw2, text2)
        sys.exit("no unique pattern within 40 instructions")
    if a.callers:
        target = int(a.callers, 16) - BASE
        table = pdata(data, secs)
        rx = re.compile(b"(?=[\xe8\xe9](....))", re.DOTALL)
        n = 0
        for rva, vsize, raw, rawsize, flags in secs:
            if not flags & 0x20000000:
                continue
            chunk = data[raw : raw + min(vsize, rawsize)]
            for m in rx.finditer(chunk):
                at = rva + m.start()
                if at + 5 + struct.unpack("<i", m.group(1))[0] != target:
                    continue
                f = containing(data, secs, at, table)
                kind = "call" if chunk[m.start()] == 0xE8 else "jmp "
                where = f"in {BASE + f[0]:#x}+{at - f[0]:#x}" if f else "in no unwind entry"
                print(f"{kind} at {BASE + at:#x} {where}")
                n += 1
        print(f"{n} caller(s)")
        return
    if a.parts:
        start = int(a.parts, 16) - BASE
        for b, e, u in pdata(data, secs):
            if primary(data, secs, b, u) == start:
                print(f"{BASE + b:#x} {BASE + e:#x}")
        return
    if a.func:
        r = containing(data, secs, int(a.func, 16) - BASE)
        if not r:
            sys.exit(f"{a.func} is in no function of the unwind table")
        print(f"{BASE + r[0]:#x} (its entry ends at {BASE + r[1]:#x})")
        return
    if a.read:
        va = int(a.read, 16)
        print(f"{struct.unpack_from('<Q', data, file_offset(secs, va - BASE))[0]:#x}")
        return
    if a.make:
        va = int(a.make, 16)
        rows = instructions(a.exe, va, 40)
        toks = []
        for raw, text in rows:
            toks += masked(raw, text)
            if len(toks) >= 12 and toks[-1] != "??":
                hits = find(data, secs, " ".join(toks))
                if hits == [va - BASE]:
                    print(" ".join(toks))
                    return
        print(f"no unique pattern within {len(rows)} instructions", file=sys.stderr)
        sys.exit(1)
    if a.check:
        bad = 0
        rows = {}
        for path in a.check:
            for line in open(path):
                m = ROW.match(line.strip())
                if m:
                    rows[m.group(2)] = m.groups()
        for kind, name, pattern, disp, end in rows.values():
            hits = find(data, secs, pattern)
            if len(hits) != 1:
                print(f"BAD  {name}: {len(hits)} matches")
                bad += 1
                continue
            if kind == "FN":
                rva = hits[0]
            elif kind == "RVA":
                rva = struct.unpack_from("<I", data, file_offset(secs, hits[0]) + int(disp))[0]
            else:
                rva = rel32(data, secs, hits[0], int(disp), int(end))
            print(f"ok   {name:48} {BASE + rva:#x}")
        sys.exit(1 if bad else 0)
    hits = find(data, secs, a.pattern)
    for h in hits[:20]:
        rva = rel32(data, secs, h, *a.call) if a.call else h
        print(f"{BASE + rva:#x}  (match at {BASE + h:#x})")
    print(f"{len(hits)} match(es)")


if __name__ == "__main__":
    main()
