#!/bin/sh
# Runs test/programs/netbench.c on bernel and on Linux with its mitigations on, booted in turn, and prints every row.
# Needs out/vmlinuz and an idle machine.
# Usage: test/netbench.sh [-r rounds] [-t tenths of a second per row] [-c processors] [-s set] [-p letters]
# The numbers and what they were taken on go to out/climb/.
set -eu
cd "$(dirname "$0")/.."
rounds=3 tenths=2 cpus=16 set=1 parts=biosj
while getopts r:t:c:s:p: o; do case $o in r) rounds=$OPTARG;; t) tenths=$OPTARG;; c) cpus=$OPTARG;; s) set=$OPTARG;; p) parts=$OPTARG;; *) exit 2;; esac; done
work=$(mktemp -d /dev/shm/netbench.XXXXXX); trap 'rm -rf "$work"' EXIT
mkdir "$work/root"; musl-gcc -static -O2 -w -o "$work/root/netbench" test/programs/netbench.c
(cd "$work/root" && ls | cpio --quiet -o -H newc) > "$work/root.cpio"
export ARCHIVE="$work/root.cpio" CPUS="$cpus" MEM=4G QEMU_MORE=-mem-prealloc
stolen() { awk '/^cpu / { print $9 }' /proc/stat; }
begin=$(stolen)
mkdir -p out/climb
out=out/climb/net-$(date -u +%Y%m%d-%H%M%S)
{ date -u '+# date %F %T'; echo "# $(nproc) processors, $(sed -n 's/^model name.*: //p' /proc/cpuinfo | head -1), Linux $(strings out/vmlinuz 2>/dev/null | grep -m1 -oE '^[0-9]+\.[0-9]+\.[0-9]+-[^ ]+' || echo unknown)"; echo "# processors $cpus, tenths $tenths, set $set"; } > "$out"
for r in $(seq "$rounds"); do
  for k in bernel linux; do
    log=$work/log
    if [ $k = bernel ]; then timeout 100 tools/run.sh init=/netbench -- "$tenths" 16 "$set" "$parts" < /dev/null > "$log" 2>&1 || :
    else timeout 100 tools/linux.sh netbench -- "$tenths" 16 "$set" "$parts" < /dev/null > "$log" 2>&1 || :; fi
    tr -d '\r' < "$log" | sed -n "s/^row /$k:net $r /p" >> "$out"
    grep -aq 'netbench done' "$log" && ! grep -aq FAILED "$log" || { echo "$k didn't finish:"; grep -av ' to 0x' "$log" | tail -12; }
  done
done
# Time the host gave to others. With more than a hundred or so a minute, take another machine.
echo "# stolen ticks $(($(stolen) - begin))" | tee -a "$out"
python3 -I test/fsbench.py "$out"
