#!/usr/bin/env python3
"""Reads JSON lines of bench/boot.py and prints the middle and the slowest of each shape."""
import collections, json, statistics, sys
rows = collections.defaultdict(list); kernels = []
for line in open(sys.argv[1]):
    r = json.loads(line)
    if r["kernel"] not in kernels: kernels.append(r["kernel"])
    rows[(r["what"], r["mem"], r["cpus"], r["kernel"])].append(r)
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
