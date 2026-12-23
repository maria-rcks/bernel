#!/bin/sh
# Runs test/programs/fsbench.c on bernel and on Linux with its mitigations on, booted in turn on the same virtual
# disk, and prints every row. Needs out/vmlinuz and an idle machine; XFS needs mkfs.xfs and, as out/xfs.ko, the module
# of that kernel. The disk is a file in memory, so what is timed is the kernels and not a drive.
# Usage: test/fsbench.sh [-r rounds] [-t tenths of a second per row] [-c processors] [-s set] [-k "kinds"] [-p parts] [-d folder]
# With -d the disk is a file in that folder instead, past the host's cache, so a flush is as slow as that drive.
# The numbers and what they were taken on go to out/climb/.
set -eu
cd "$(dirname "$0")/.."
rounds=2 tenths=1 cpus=16 set=1 parts=sbf folder= kinds='bernel:ext4 linux:ext4 linux:xfs bernel:tmpfs linux:tmpfs'
while getopts r:t:c:s:k:p:d: o; do case $o in r) rounds=$OPTARG;; t) tenths=$OPTARG;; c) cpus=$OPTARG;; s) set=$OPTARG;; k) kinds=$OPTARG;; p) parts=$OPTARG;; d) folder=$OPTARG;; *) exit 2;; esac; done
work=$(mktemp -d /dev/shm/fsbench.XXXXXX); trap 'rm -rf "$work"' EXIT
mkdir "$work/root"; musl-gcc -static -O2 -w -o "$work/root/fsbench" test/programs/fsbench.c
[ -r out/xfs.ko ] && cp out/xfs.ko "$work/root/xfs.ko"
(cd "$work/root" && ls | cpio --quiet -o -H newc) > "$work/root.cpio"
# All memory is there from the start. Else the first use of each page times the host, not the kernel.
export ARCHIVE="$work/root.cpio" CPUS="$cpus" MEM=4G DISK="$work/disk" CACHE=writeback QEMU_MORE=-mem-prealloc
[ -z "$folder" ] || { DISK=$(mktemp "$folder/fsbench.XXXXXX") CACHE=none; trap 'rm -rf "$work"; rm -f "$DISK"' EXIT; }
stolen() { awk '/^cpu / { print $9 }' /proc/stat; }
begin=$(stolen)
mkdir -p out/climb
out=out/climb/$(date -u +%Y%m%d-%H%M%S)-$(git rev-parse --short HEAD 2>/dev/null || echo none)
{ echo "# commit $(git rev-parse HEAD 2>/dev/null || cat .commit 2>/dev/null || echo unknown)"; date -u '+# date %F %T'; echo "# $(nproc) processors, $(sed -n 's/^model name.*: //p' /proc/cpuinfo | head -1), Linux $(strings out/vmlinuz 2>/dev/null | grep -m1 -oE '^[0-9]+\.[0-9]+\.[0-9]+-[^ ]+' || echo unknown)"; echo "# processors $cpus, tenths $tenths, set $set, disk in ${folder:-memory}"; } > "$out"
for r in $(seq "$rounds"); do
  for k in $kinds; do
    fs=${k#*:} log=$work/log
    truncate -s 0 "$DISK"; truncate -s 3G "$DISK"
    case $fs in ext4) mkfs.ext4 -q "$DISK";; xfs) mkfs.xfs -q "$DISK" || continue;; esac
    case $k in
      bernel:*) timeout 100 tools/run.sh init=/fsbench -- "$fs" "$tenths" "$cpus" "$set" "$parts" < /dev/null > "$log" 2>&1 || :;;
      *) timeout 100 tools/linux.sh fsbench -- "$fs" "$tenths" "$cpus" "$set" "$parts" < /dev/null > "$log" 2>&1 || :;;
    esac
    tr -d '\r' < "$log" | grep -a ' x[0-9]* [^ ]* [a-zMB/]*$' | sed -n "s/^row /$k $r /p" >> "$out"
    grep -aq 'fsbench done' "$log" || { echo "$k didn't finish:"; grep -av ' to 0x' "$log" | tail -12; }
  done
done
# Time the host gave to others. With more than a hundred or so a minute, take another machine.
echo "# stolen ticks $(($(stolen) - begin))" | tee -a "$out"
echo "$out"
python3 -I test/fsbench.py "$out"
