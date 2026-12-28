#!/usr/bin/env python3
"""Writes what bench/rivals.py and bench/boot.py measured into docs/numbers.md and the two pictures of the README,
with their words for who can't see them.

Usage: bench/bars.py rivals.json boot.jsonl.
"""
import collections, json, os, re, statistics, sys
import races

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
US, ORDER = "bernel", ["bernel", "Ubuntu's Linux", "same, mitigations off", "small Linux", "Asterinas", "Unikraft", "gVisor, systrap", "gVisor, KVM"]
BOOT = {"bernel": "bernel", "linux-ubuntu": "Ubuntu's Linux", "linux-small": "small Linux", "asterinas": "Asterinas", "unikraft": "Unikraft", "gvisor": "gVisor, KVM"}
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

def table(rows, *, boots=False):
    """Keep only eligible series in rows so the charts use the same samples."""
    if boots:
        rounds = None  # The separate boot.jsonl run can have different coverage.
    elif "rounds" in rows:
        rounds = rows.pop("rounds")
        if type(rounds) is not int or rounds < 1:
            sys.exit("invalid rival round count")
    else:
        # Older files only recorded samples. All calls shared one round count.
        rounds = max((len(v) for by in rows.values() for v in by.values() if v), default=0)
    count = collections.Counter()
    out = ["| | " + " | ".join(ORDER) + " | bernel |", "|---|" + "--:|" * len(ORDER) + "---|"]
    for name, samples in rows.items():
        by = {}
        for k, v in samples.items():
            if not v: continue
            if rounds is not None and len(v) != rounds:
                print(f"{name}, {k}: excluded n={len(v)}/{rounds}", file=sys.stderr)
                continue
            by[k] = v
        rows[name] = by
        how = "-"
        if US in by and len(by) > 1:
            how, best = verdict(by)
            count[how] += 1
        # Of the level ones, say who has the better middle.
        if how == "level":
            leads = statistics.median(by[best]) < statistics.median(by[US])
            if leads: count["led"] += 1
            how = f"level, {best if leads else US} leads"
        out.append(f"| {name} | " + " | ".join(cell(by.get(k)) for k in ORDER) + f" | {'**behind** ' + best if how == 'behind' else how} |")
    return out, count

def main():
    calls = json.load(open(sys.argv[1]))
    boots = collections.defaultdict(lambda: collections.defaultdict(list))
    first = "start the machine, to the first program's first line, ms"
    for line in open(sys.argv[2]):
        r = json.loads(line); k = BOOT[r["kernel"]]
        if r["what"] == "first" and r["first_ms"]: boots[first][k].append(r["first_ms"])
        if r["what"] == "script" and r["last_ms"]: boots["the same, to the end of a shell script, ms"][k].append(r["last_ms"])
        if r["what"] == "script" and r["used_kb"]: boots["memory in use after it, MiB"][k].append(r["used_kb"] / 1024)
    one, a = table(calls)
    two, b = table(boots, boots=True)
    total = a + b
    n = total["fastest"] + total["level"] + total["behind"]
    count = f"Of {n} rows bernel is fastest in {total['fastest']}, level in {total['level']} and behind in {total['behind']}, always against the best of all others. In {total['led']} of the level ones somebody else has the better middle."
    path = os.path.join(ROOT, "docs", "numbers.md")
    text = open(path).read()
    for mark, lines in (("count", [count]), ("calls", one), ("boots", two)):
        text, k = re.subn(rf"(<!-- {mark} -->\n).*?(<!-- end -->)", lambda m: m[1] + "\n".join(lines) + "\n" + m[2], text, flags=re.S)
        assert k == 1, mark
    tests = []
    rows = [("Start the machine", "ms", boots.get(first, {}))]
    rows += [(title, "ns", calls.get(row, {})) for title, row in CHART]
    for title, unit, by in rows:
        bars = {}
        for k, v in by.items():
            if k == "same, mitigations off" or not v: continue
            value, name = statistics.median(v), SHORT.get(k, k)
            bars[name] = min(value, bars.get(name, value))
        if bars:
            tests.append((title, unit, bars))
    if not tests:
        sys.exit("no complete chart samples")
    open(path, "w").write(text)
    for mode, svg in races.races(US, tests).items():
        open(os.path.join(ROOT, "docs", f"numbers-{mode}.svg"), "w").write(svg)
    print(count)
    path = os.path.join(ROOT, "README.md")
    text, k = re.subn(r'(docs/numbers-light.svg" alt=")[^"]*', lambda m: m[1] + races.words(tests), open(path).read())
    assert k == 1
    open(path, "w").write(text)

main()
