#!/usr/bin/env python3
"""Prints one or more results of test/fsbench.sh or test/netbench.sh as a table.

Machines differ, and one machine differs from minute to minute. So bernel is only compared with Linux in the same round
on the same machine: how many times as fast it was there. The table has the median of that over all rounds, and the
lowest and highest. The times are medians too, only to give an idea.

With --against OLD..., it shows how this result differs from an older one, in the same terms.
"""
import argparse, collections, re, statistics
KINDS = ('bernel:ext4', 'linux:ext4', 'linux:xfs', 'bernel:tmpfs', 'linux:tmpfs')
PAIRS = (('ext4', 'bernel:ext4', ('linux:ext4', 'linux:xfs')), ('tmpfs', 'bernel:tmpfs', ('linux:tmpfs',)),
         ('net', 'bernel:net', ('linux:net',)))

def read(paths):
    rows, units = collections.OrderedDict(), {}
    for path in paths:
        for line in open(path):
            m = re.fullmatch(r'(\S+) (\d+) (.+) x(\d+) (\S+) (ns|ms|MB/s)', line.strip())
            if not m: continue
            kind, turn, name, n, value, unit = m.groups()
            rows.setdefault((name, int(n)), collections.defaultdict(dict))[kind][path, turn] = float(value)
            units[name, int(n)] = unit
    return rows, units

def times_faster(row, unit, ours, theirs):
    """For each round: our speed divided by that of the fastest Linux there."""
    out = []
    for turn, v in row.get(ours, {}).items():
        best = [row[t][turn] for t in theirs if turn in row.get(t, {})]
        if best: out.append(v / max(best) if unit == 'MB/s' else min(best) / v)
    return out

short = lambda v: f'{v:.0f}' if v >= 100 else f'{v:.3g}'
p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument('results', nargs='+')
p.add_argument('--against', nargs='+')
p.add_argument('--lost', action='store_true', help='only the rows where Linux is faster, worst first')
a = p.parse_args()
rows, units = read(a.results)
old = read(a.against)[0] if a.against else {}
lines, counts = [], collections.Counter()
for key, row in rows.items():
    for fs, ours, theirs in PAIRS:
        x = times_faster(row, units[key], ours, theirs)
        if not x: continue
        mid = statistics.median(x)
        counts['lost' if mid < 1 else 'won'] += 1
        cells = [short(statistics.median(row[k].values())) if row.get(k) else '-' for k in (ours, *theirs)] + ['-'] * (2 - len(theirs))
        text = f"{fs:6}{key[0]:42}x{key[1]:<3}{cells[0]:>9}{cells[1]:>9}{cells[2]:>9} {units[key]:5}{mid:7.2f}x  {min(x):.2f} to {max(x):.2f}"
        before = times_faster(old.get(key, {}), units[key], ours, theirs)
        if before: text += f'   was {statistics.median(before):.2f}x'
        lines.append((mid, text + ('' if mid >= 1 else '  LOST')))
if a.lost: lines = sorted(x for x in lines if x[0] < 1)
print(f"{'':6}{'':42}{'':4}{'bernel':>9}{'Linux':>9}{'XFS':>9}")
for _, text in lines: print(text)
print(f"won {counts['won']}, lost {counts['lost']}, rounds {len({t for r in rows.values() for k in r.values() for t in k})}")
