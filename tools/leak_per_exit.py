#!/usr/bin/env python3
"""Per-exit memory growth from two heaptrack "leaked" flamegraph files (heaptrack_print -F ... --flamegraph-cost-type
leaked): one run with 1 exit to the menu, one with N. Prints the growth per extra exit, grouped by the game function
that allocated it (the innermost frame that is not an allocator or container)."""
import collections, re, sys

HEX = re.compile(r'0x[0-9a-f]+')
SKIP = re.compile(r'^(operator new|malloc|calloc|realloc|std::|void std|bool std|__gnu_cxx|CPdxArray|CArray|CString|CList|'
                  r'CHashTable|CPdxHash|\?|<unresolved|aligned_alloc|posix_memalign|CMemory|void\* |unsigned |$|'
                  r'[a-z_]+alloc|Gfx|CreateVertex|CreateIndex|CHashMap|CVector|CPdxUnorderedMap|CFlatMap|CSparseArray)')


def load(path):
    d = collections.Counter()
    for line in open(path):
        line = line.rstrip('\n')
        i = line.rfind(' ')
        d[HEX.sub('?', line[:i])] += int(line[i + 1:])
    return d


def main():
    one, many, extra = sys.argv[1], sys.argv[2], int(sys.argv[3])
    top = int(sys.argv[4]) if len(sys.argv) > 4 else 15
    a, b = load(one), load(many)
    diff = {k: b[k] - a[k] for k in set(a) | set(b)}
    mb = extra * 1048576
    print(f"growth per exit: {sum(diff.values()) / mb:.2f} MB")
    by = collections.Counter()
    via = collections.defaultdict(collections.Counter)
    for k, v in diff.items():
        frames = [re.sub(r'\(.*', '', f) for f in k.split(';')]
        j = next((j for j in range(len(frames) - 1, -1, -1) if not SKIP.match(frames[j])), 0)
        by[frames[j]] += v
        via[frames[j]][' > '.join(frames[max(0, j - 3):j])] += v
    for name, v in by.most_common(top):
        print(f"{v / mb:7.2f} MB  {name[:80]}")
        print(f"             via {via[name].most_common(1)[0][0][:170]}")


main()
