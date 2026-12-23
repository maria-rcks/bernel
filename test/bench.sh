#!/bin/sh
# Runs test/programs/bench.c on bernel, on Linux, and on Linux without its processor bug mitigations, booted in turn.
# Needs out/vmlinuz and an idle machine. Usage: test/bench.sh [rounds]
#
# On a shared host others take time away, and that slows some kernels more than others. So each boot is judged by the
# time the host took during it, and by nothing else: more than TAKEN ticks of 10 ms, and it is done again, up to five
# times. The same rule holds for every kernel, and the output says how often it was needed.
cd "$(dirname "$0")/.."
export ARCHIVE=out/programs.cpio CPUS=2 MEM=1G
out=$(mktemp)
stolen() { awk '/^cpu /{print $9}' /proc/stat; }
one() { # name, command...
  name=$1; shift
  for try in 1 2 3 4 5; do
    before=$(stolen)
    rows=$(timeout 30 "$@" < /dev/null 2>&1 | tr -d '\r' | sed -n 's/^.*bench /row /p;s/^bench /row /p')
    took=$(($(stolen) - before))
    if [ "$took" -le "${TAKEN:-2}" ]; then echo "$rows" | sed "s/^row/$name/" >> "$out"; echo "kept $name $took" >> "$out.host"; return; fi
    echo "again $name $took" >> "$out.host"
  done
}
for r in $(seq "${1:-5}"); do
  one bernel tools/run.sh quiet init=/bench
  one linux tools/linux.sh bench
  one linux-off tools/linux.sh bench mitigations=off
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
print('nanoseconds each: middle of the middles, and the fastest and slowest boot in brackets')
print(f"{'':32}{'bernel':>26}{'linux':>26}{'linux, no mitig.':>26}")
for n in names:
    cells = []
    for k in ('bernel', 'linux', 'linux-off'):
        v = [m for _, m in rows[n][k]]
        cells.append(f'{statistics.median(v):.0f} ({min(v):.0f} to {max(v):.0f})' if v else '-')
    print(f'{n:32}' + ''.join(f'{c:>26}' for c in cells))
host = [l.split() for l in open(sys.argv[1] + '.host')]
for k in ('bernel', 'linux', 'linux-off'):
    kept = [int(t) for w, n, t in host if n == k and w == 'kept']
    print(f"{k}: {len(kept)} boots kept, {sum(kept)} ticks taken from them; {sum(1 for w, n, _ in host if n == k and w == 'again')} done again because the host took more")
P
