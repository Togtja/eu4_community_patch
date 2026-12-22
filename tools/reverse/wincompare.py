#!/usr/bin/env python3
"""Compare two Windows eu4.exe builds function by function, for the rows of WindowsSigs.inc.

  tools/reverse/wincompare.py KNOWN.exe OTHER.exe src/game/windows/WindowsSigs.inc [--show NAME]

Each function row (FN, CALL) is found in both executables. All of the function's pieces in the unwind table are
disassembled in both and compared with addresses masked: call, jump and rip-relative targets become placeholders, while
every other number (struct offsets, vtable slots, sizes, constants) must be equal. "same" therefore means the
function reads and writes the same fields in both builds, and code offsets into it (return addresses) are the same.
A function without unwind entry is read up to its int3 padding.
Variable rows (VAR, RVA) are only reported as found. --show NAME prints both normalized listings of one row.

  tools/reverse/wincompare.py KNOWN.exe OTHER.exe --locate 0x1408A2F10

finds the function at that address of KNOWN in OTHER, for a row whose pattern does not match there: a pattern from
its first instructions with addresses, memory displacements and immediates as "??" (those may differ between builds),
made longer until it matches once in OTHER.
"""
import argparse
import re
import subprocess
import sys

sys.path.insert(0, __import__("os").path.dirname(__file__))
import winsig  # noqa: E402

ADDR = re.compile(r"\b0x14[0-9a-f]{7}\b")
RIP = re.compile(r"-?0x[0-9a-f]+\(%rip\)")
NOTE = re.compile(r"\s*<[^>]*>|\s*#.*$")


def resolve(data, secs, kind, pattern, disp, end):
    hits = winsig.find(data, secs, pattern)
    if len(hits) != 1:
        return None
    if kind == "FN":
        return hits[0]
    if kind == "RVA":
        import struct
        return struct.unpack_from("<I", data, winsig.file_offset(secs, hits[0]) + int(disp))[0]
    return winsig.rel32(data, secs, hits[0], int(disp), int(end))


def pieces(data, secs):
    """For each function start: the (begin, end) RVAs of all its unwind entries (chained ones too), in address order."""
    out = {}
    for b, e, u in winsig.pdata(data, secs):
        out.setdefault(winsig.primary(data, secs, b, u), []).append((b, e))
    return {k: sorted(v) for k, v in out.items()}


def listing(exe, parts):
    lines = []
    for b, e in parts:
        text = subprocess.run(
            ["llvm-objdump", "-d", "--no-show-raw-insn", f"--start-address={winsig.BASE + b:#x}",
             f"--stop-address={winsig.BASE + e:#x}", exe],
            capture_output=True, text=True, check=True).stdout
        for line in text.splitlines():
            m = re.match(r"\s*[0-9a-f]+:\s+(.*)", line)
            if not m:
                continue
            ins = NOTE.sub("", RIP.sub("R(%rip)", ADDR.sub("A", m.group(1)))).strip()
            lines.append(re.sub(r"\s+", " ", ins))
    return lines


def leaf(exe, rva):
    """A function without unwind entry (a leaf): up to the int3 padding after it, at most 0x300 bytes."""
    out = []
    for ins in listing(exe, [(rva, rva + 0x300)]):
        if ins.startswith("int3"):
            break
        out.append(ins)
    return out


def loose(raw, text):
    """Pattern tokens of one instruction for --locate: winsig's masking, plus displacements and immediates."""
    toks = winsig.masked(raw, text)
    if re.search(r"0x[0-9a-f]+\(%r(?!ip)", text) or "$" in text:
        i = 0
        while i < len(raw) and (0x40 <= raw[i] <= 0x4F or raw[i] in (0x66, 0xF2, 0xF3)):
            i += 1
        i += 2 if i < len(raw) and raw[i] == 0x0F else 1
        keep = i + (1 if re.search(r"\(%r", text) else 0)  # the ModRM byte
        toks[keep:] = ["??"] * (len(raw) - keep)
    return toks


def locate(known, other, va):
    odata = open(other, "rb").read()
    osecs = winsig.sections(odata)
    toks = []
    for raw, text in winsig.instructions(known, va, 120):
        toks += loose(raw, text)
        if len(toks) < 16 or toks[-1] == "??":
            continue
        hits = winsig.find(odata, osecs, " ".join(toks))
        if len(hits) == 1:
            print(f"{winsig.BASE + hits[0]:#x}")
            return
        if not hits:
            sys.exit(f"no match in {other} after {len(toks)} bytes")
    sys.exit("still more than one match after 120 instructions")


def main():
    if "--locate" in sys.argv:
        known, other, _, va = sys.argv[1:5]
        return locate(known, other, int(va, 16))
    ap = argparse.ArgumentParser()
    ap.add_argument("known")
    ap.add_argument("other")
    ap.add_argument("inc")
    ap.add_argument("--show")
    a = ap.parse_args()
    exes = []
    for path in (a.known, a.other):
        data = open(path, "rb").read()
        secs = winsig.sections(data)
        exes.append((path, data, secs, pieces(data, secs)))
    counts = {"same": 0, "differs": 0, "missing": 0, "var": 0}
    for line in open(a.inc):
        m = winsig.ROW.match(line.strip())
        if not m:
            continue
        kind, name, pattern, disp, end = m.groups()
        if a.show and name != a.show:
            continue
        rvas = [resolve(d, s, kind, pattern, disp, end) for _, d, s, _ in exes]
        if None in rvas:
            print(f"missing  {name}: found in {'neither' if rvas == [None, None] else 'one build only'}")
            counts["missing"] += 1
            continue
        if kind in ("VAR", "RVA"):
            counts["var"] += 1
            continue
        lists = []
        for (path, _, _, parts), rva in zip(exes, rvas):
            lists.append(listing(path, parts[rva]) if rva in parts else leaf(path, rva))
        if a.show:
            for (path, *_), lst in zip(exes, lists):
                print(f"== {path}")
                print("\n".join(lst))
            return
        if lists[0] == lists[1] and lists[0]:
            counts["same"] += 1
            continue
        diff = sum(x != y for x, y in zip(*lists)) + abs(len(lists[0]) - len(lists[1]))
        print(f"differs  {name}: {len(lists[0])} vs {len(lists[1])} instructions, {diff} differ")
        counts["differs"] += 1
    print(f"{counts['same']} same, {counts['differs']} differ, {counts['missing']} missing, {counts['var']} variables found")


if __name__ == "__main__":
    main()
