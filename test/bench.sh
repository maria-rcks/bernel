#!/bin/sh
# Runs test/programs/bench.c on bernel, on Linux, and on Linux without its processor bug mitigations, booted in turn.
# Needs out/vmlinuz and an idle machine. Usage: test/bench.sh [rounds]
cd "$(dirname "$0")/.."
export ARCHIVE=out/programs.cpio CPUS=2 MEM=1G
out=$(mktemp)
for r in $(seq "${1:-5}"); do
  timeout 30 tools/run.sh init=/bench < /dev/null | tr -d '\r' | sed -n 's/^bench/bernel/p' >> "$out"
  timeout 30 tools/linux.sh bench < /dev/null | tr -d '\r' | sed -n 's/^.*bench /linux /p' >> "$out"
  timeout 30 tools/linux.sh bench mitigations=off < /dev/null | tr -d '\r' | sed -n 's/^.*bench /linux-off /p' >> "$out"
done
python3 -I - "$out" <<'P'
import sys, collections, statistics
rows = collections.defaultdict(lambda: collections.defaultdict(list)); names = []
for line in open(sys.argv[1]):
    kernel, rest = line.split(None, 1)
    *name, best, middle = rest.split()
    name = ' '.join(name)
    if name not in names: names.append(name)
    rows[name][kernel].append((float(best), float(middle)))
print('nanoseconds each: middle of the middles, and the slowest boot in brackets')
print(f"{'':26}{'bernel':>18}{'linux':>18}{'linux, no mitig.':>18}")
for n in names:
    cells = []
    for k in ('bernel', 'linux', 'linux-off'):
        v = [m for _, m in rows[n][k]]
        cells.append(f'{statistics.median(v):.0f} ({max(v):.0f})' if v else '-')
    print(f'{n:26}' + ''.join(f'{c:>18}' for c in cells))
print('boots of each:', len(rows[names[0]]['bernel']), len(rows[names[0]]['linux']), len(rows[names[0]]['linux-off']))
P
