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
for what, key, text in (("first", "first_ms", "to the first program"), ("script", "last_ms", "to the end of a shell script")):
    for mem in ("512M", "8G"):
        for cpus in (1, 2, 16):
            if any((what, mem, cpus, k) in rows for k in kernels):
                print(f"| {text} | {cpus} | {mem} | " + " | ".join(cell(rows[(what, mem, cpus, k)], key) for k in kernels) + " |")
for mem in ("512M", "8G"):
    for cpus in (1, 2, 16):
        if any((("script", mem, cpus, k) in rows) for k in kernels):
            print(f"| KiB in use after the script | {cpus} | {mem} | " + " | ".join(cell(rows[("script", mem, cpus, k)], "used_kb") for k in kernels) + " |")
