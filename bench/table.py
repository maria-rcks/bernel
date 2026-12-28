#!/usr/bin/env python3
"""Reads JSON lines of bench/boot.py and prints the middle and the slowest of each shape."""
import collections, json, math, statistics, sys
rows = collections.defaultdict(list)
by_kernel = collections.defaultdict(list)
for number, line in enumerate(open(sys.argv[1]), 1):
    r = json.loads(line)
    for field in ("first_ms", "last_ms", "used_kb"):
        value = r.get(field)
        if value is not None and (type(value) not in (int, float) or not 0 <= value < math.inf):
            sys.exit(f"Expected finite nonnegative {field} for {r['kernel']} on line {number}, got {value!r}")
    by_kernel[r["kernel"]].append(r)
    rows[(r["what"], r["mem"], r["cpus"], r["kernel"])].append(r)
if any("stolen" in r or "ticks" in r or "again" in r for rs in by_kernel.values() for r in rs):
    # Counted over all processors, also idle ones, so even a small share can hurt.
    for k, boots in by_kernel.items():
        measured = [r for r in boots if r.get("stolen") is not None and (r.get("ticks") or 0) > 0]
        host = "host time unavailable"
        if measured:
            share = 100 * sum(r["stolen"] for r in measured) / sum(r["ticks"] for r in measured)
            worst = max(100 * r["stolen"] / r["ticks"] for r in measured)
            host = f"the host took {share:.2f}% of the time, at worst {worst:.1f}% of one boot"
            if len(measured) < len(boots):
                host += f" ({len(measured)} of {len(boots)} boots measured)"
        print(f"{k}: {host}; {sum(r.get('again', 0) for r in boots)} boots done again.")
    print()
kernels = sorted(by_kernel, key=lambda k: (k != "bernel", k))
def cell(rs, key):
    v = [r[key] for r in rs if r.get(key) is not None]
    missing = len(rs) - len(v)
    return (f"{statistics.median(v):.0f} ({max(v):.0f})" if v else "-") + (f" !{missing}" if missing else "")
print("| milliseconds from starting the machine | processors | memory | " + " | ".join(kernels) + " |")
print("|---|---|---|" + "---|" * len(kernels))
size = lambda m: int(m[:-1]) * (1024 if m[-1] == "G" else 1)
shapes = sorted({(m, c) for (_, m, c, _) in rows}, key=lambda s: (size(s[0]), s[1]))
for what, key, text in (("first", "first_ms", "to the first program"), ("script", "last_ms", "to the end of a shell script"), ("script", "used_kb", "KiB in use after the script")):
    for mem, cpus in shapes:
        print(f"| {text} | {cpus} | {mem} | " + " | ".join(cell(rows[(what, mem, cpus, k)], key) for k in kernels) + " |")
