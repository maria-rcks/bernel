#!/usr/bin/env python3
"""Reads JSON lines of bench/boot.py and prints the middle and the slowest of each shape."""
import collections, json, statistics, sys
rows = collections.defaultdict(list); kernels = []
for line in open(sys.argv[1]):
    r = json.loads(line)
    if r["kernel"] not in kernels: kernels.append(r["kernel"])
    rows[(r["what"], r["mem"], r["cpus"], r["kernel"])].append(r)
taken = [r for rs in rows.values() for r in rs if "stolen" in r]
if taken:
    # Counted over all processors, also idle ones, so even a small share can hurt.
    for k in kernels:
        mine = [r for r in taken if r["kernel"] == k]
        print(f"{k}: the host took {100 * sum(r['stolen'] for r in mine) / sum(r['ticks'] for r in mine):.2f}% of the time, at worst {max(100 * r['stolen'] / max(r['ticks'], 1) for r in mine):.1f}% of one boot; {sum(r.get('again', 0) for r in mine)} boots done again.")
    print()
kernels.sort(key=lambda k: (k != "bernel", k))
def cell(rs, key):
    v = [r[key] for r in rs if r[key] is not None]
    missing = len(rs) - len(v)
    return (f"{statistics.median(v):.0f} ({max(v):.0f})" if v else "-") + (f" !{missing}" if missing else "")
print("| milliseconds from starting the machine | processors | memory | " + " | ".join(kernels) + " |")
print("|---|---|---|" + "---|" * len(kernels))
size = lambda m: int(m[:-1]) * (1024 if m[-1] == "G" else 1)
shapes = sorted({(m, c) for (_, m, c, _) in rows}, key=lambda s: (size(s[0]), s[1]))
for what, key, text in (("first", "first_ms", "to the first program"), ("script", "last_ms", "to the end of a shell script"), ("script", "used_kb", "KiB in use after the script")):
    for mem, cpus in shapes:
        print(f"| {text} | {cpus} | {mem} | " + " | ".join(cell(rows[(what, mem, cpus, k)], key) for k in kernels) + " |")
