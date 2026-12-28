#!/usr/bin/env python3
"""Writes what bench/rivals.py and bench/boot.py measured into docs/numbers.md and the two pictures of the README,
with their words for who can't see them.

Usage: bench/bars.py rivals.json boot.jsonl. Use one boot configuration, e.g. bench/boot.py 9 2,4G.
"""
import collections, json, math, os, re, statistics, sys
import races

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
US, ORDER = "bernel", ["bernel", "Ubuntu's Linux", "same, mitigations off", "small Linux", "Asterinas", "Unikraft", "gVisor, systrap", "gVisor, KVM"]
BOOT = {"bernel": "bernel", "linux-ubuntu": "Ubuntu's Linux", "linux-small": "small Linux", "asterinas": "Asterinas", "unikraft": "Unikraft", "gvisor": "gVisor, KVM"}
FIRST = "start the machine, to the first program's first line, ms"
# Rows of the picture: what the README calls them.
CHART = [("Start a program", "vfork, exec, exit, wait"), ("Fork a process", "fork, exit, wait"), ("Start and join a thread", "thread, start and join"),
         ("Page fault", "page fault, 4 KiB"), ("One byte through a pipe", "pipe, one byte in and out")]
SHORT = {"Ubuntu's Linux": "Ubuntu", "gVisor, systrap": "gVisor", "gVisor, KVM": "gVisor"}

def verdict(by):
    """Against the best of all others: ahead or behind only when the ranges of all boots don't touch."""
    best = min((n for n in by if n != US), key=lambda n: statistics.median(by[n]))
    if max(by[US]) < min(by[best]): return "fastest", best
    if min(by[US]) > max(by[best]): return "behind", best
    return "level", best

def cell(v):
    digits = 1 if v and statistics.median(v) < 20 else 0
    return f"{statistics.median(v):,.{digits}f} ({min(v):,.{digits}f} to {max(v):,.{digits}f})" if v else "-"

def table(rows):
    count = collections.Counter()
    out = ["| | " + " | ".join(ORDER) + " | bernel |", "|---|" + "--:|" * len(ORDER) + "---|"]
    for name, by in rows.items():
        by = {k: v for k, v in by.items() if v}
        for k in by:
            if k not in ORDER: sys.exit(f"{name} has measurements for kernel {k!r} with no table column")
        if US not in by or len(by) < 2:
            sys.exit(f"{name} requires measurements for {US} and at least one other kernel in the table")
        how, best = verdict(by)
        count[how] += 1
        # Of the level ones, name a leader only when the medians differ.
        if how == "level":
            ours, theirs = statistics.median(by[US]), statistics.median(by[best])
            if theirs < ours:
                count["led"] += 1
                how = f"level, {best} leads"
            elif ours < theirs:
                how = f"level, {US} leads"
        out.append(f"| {name} | " + " | ".join(cell(by.get(k)) for k in ORDER) + f" | {'**behind** ' + best if how == 'behind' else how} |")
    return out, count

def unique_keys(pairs, source):
    obj = {}
    for key, value in pairs:
        if key in obj: sys.exit(f"Duplicate JSON key {key!r} in {source}")
        obj[key] = value
    return obj

def main():
    calls = json.load(open(sys.argv[1]), object_pairs_hook=lambda pairs: unique_keys(pairs, sys.argv[1]))
    if not isinstance(calls, dict): sys.exit(f"Expected an object of call metrics in {sys.argv[1]}")
    for metric, by in calls.items():
        if not isinstance(by, dict): sys.exit(f"Expected an object keyed by kernel for {metric}")
        for k, samples in by.items():
            if not isinstance(samples, list): sys.exit(f"Expected a list of {metric} measurements for {k}")
            for value in samples:
                if type(value) not in (int, float) or not 0 <= value < math.inf:
                    sys.exit(f"Expected a finite nonnegative {metric} measurement for {k}, got {value!r}")
    boots = collections.defaultdict(lambda: collections.defaultdict(list))
    shape = None
    for number, line in enumerate(open(sys.argv[2]), 1):
        r = json.loads(line, object_pairs_hook=lambda pairs: unique_keys(pairs, f"{sys.argv[2]} line {number}"))
        # Older inputs can omit both fields, but must not be pooled with tagged boots.
        cpus, mem = r.get("cpus"), r.get("mem")
        if "cpus" in r or "mem" in r:
            if type(cpus) is not int or cpus <= 0:
                sys.exit(f"Expected positive integer cpus on boot line {number}, got {cpus!r}")
            if not isinstance(mem, str) or not re.fullmatch(r"0*[1-9][0-9]*[MG]", mem):
                sys.exit(f"Expected positive mem size such as 512M or 4G on boot line {number}, got {mem!r}")
        current = (cpus, mem)
        if shape is None: shape = current
        if current != shape:
            sys.exit(f"Mixed boot configurations (cpus, mem): expected {shape}, got {current} on line {number}")
        k = BOOT.get(r["kernel"])
        if k is None: sys.exit(f"Unknown boot kernel {r['kernel']!r} on line {number}")
        what = r.get("what")
        if what not in ("first", "script"):
            sys.exit(f"Expected boot field 'what' to be 'first' or 'script' on line {number}, got {what!r}")
        for field in ("first_ms", "last_ms", "used_kb"):
            value = r.get(field)
            if value is not None and (type(value) not in (int, float) or not 0 <= value < math.inf):
                sys.exit(f"Expected finite nonnegative {field} for {k} on line {number}, got {value!r}")
        if what == "first" and r.get("first_ms") is not None: boots[FIRST][k].append(r["first_ms"])
        if what == "script" and r.get("last_ms") is not None: boots["the same, to the end of a shell script, ms"][k].append(r["last_ms"])
        if what == "script" and r.get("used_kb") is not None: boots["memory in use after it, MiB"][k].append(r["used_kb"] / 1024)
    rows = [("Start the machine", "ms", "first_ms", boots.get(FIRST, {}))]
    rows += [(title, "ns", row, calls.get(row) or {}) for title, row in CHART]
    tests = []
    for title, unit, metric, by in rows:
        bars = {}
        for k, v in by.items():
            if k == "same, mitigations off" or not v: continue
            value, name = statistics.median(v), SHORT.get(k, k)
            bars[name] = min(value, bars.get(name, value))
        if US not in bars or len(bars) < 2:
            sys.exit(f"{title} requires {metric} measurements for {US} and at least one other kernel in the chart")
        if not any(bars.values()):
            sys.exit(f"{title} cannot chart all-zero measurements for {metric}")
        tests.append((title, unit, bars))

    one, a = table(calls)
    two, b = table(boots)
    total = a + b
    n = total["fastest"] + total["level"] + total["behind"]
    count = f"Of {n} rows bernel is fastest in {total['fastest']}, level in {total['level']} and behind in {total['behind']}, always against the best of all others. In {total['led']} of the level ones somebody else has the better middle."
    numbers = os.path.join(ROOT, "docs", "numbers.md")
    text = open(numbers).read()
    for mark, lines in (("count", [count]), ("calls", one), ("boots", two)):
        text, k = re.subn(rf"(<!-- {mark} -->\n).*?(<!-- end -->)", lambda m: m[1] + "\n".join(lines) + "\n" + m[2], text, flags=re.S)
        if k != 1: sys.exit(f"Expected one {mark} section in docs/numbers.md")
    images = races.races(US, tests)
    readme = os.path.join(ROOT, "README.md")
    summary, k = re.subn(r'(docs/numbers-light.svg" alt=")[^"]*', lambda m: m[1] + races.words(tests), open(readme).read())
    if k != 1: sys.exit("Expected one numbers-light.svg image in README.md")

    open(numbers, "w").write(text)
    for mode, svg in images.items():
        open(os.path.join(ROOT, "docs", f"numbers-{mode}.svg"), "w").write(svg)
    open(readme, "w").write(summary)
    print(count)

main()
