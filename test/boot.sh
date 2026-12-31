#!/bin/sh
# Boots out/bernel in several ways at once and checks what each one prints. Needs QEMU; takes seconds with KVM.
# Usage: test/boot.sh [kvm|tcg]
cd "$(dirname "$0")/.."
export ACCEL=${1:-kvm}
# These boots have no programs, also when the caller has some.
unset ARCHIVE DISK
[ "$ACCEL" = kvm ] && limit=10 || limit=50
dir=$(mktemp -d)
# name, processors, memory, exit status (33 = fine, 35 = panic), text that must appear, command line
one() {
  CPUS=$2 MEM=$3 CPU_FLAGS=$CPU_FLAGS timeout $limit tools/run.sh $6 > "$dir/$1" 2>&1 < /dev/null
  got=$?
  if [ $got = "$4" ] && grep -qE "$5" "$dir/$1"; then echo "ok   $1"
  else echo "FAIL $1: exit $got, wanted $4 and /$5/"; grep -v " to 0x" "$dir/$1" | tail -${LINES_SHOWN:-14}; fi
}
one one-cpu 1 256M 33 'all ok' selftest &
one four-cpus 4 1G 33 'processors running: 4' selftest &
one sixteen-cpus 16 8G 33 'processors running: 16' selftest &
one data 2 256M 35 'page fault.*error 0x11' die=data &
one direct 2 256M 35 'page fault.*error 0x11' die=direct &
CPU_FLAGS=,-x2apic one old-apic 4 256M 33 'all ok' selftest &
CPU_FLAGS=,-tsc-deadline one periodic-timer 2 256M 33 'all ok' selftest &
CPU_FLAGS=,-pdpe1gb one no-huge-pages 2 5G 33 'all ok' selftest &
one big-memory 2 5G 33 'all ok' selftest &
one panic 2 256M 35 'bn_run' die=panic &
one overflow 2 256M 35 'integer overflow at .*main.blood:' die=overflow &
one bounds 2 256M 35 'index out of range: 102 of 4' die=bounds &
one null 2 256M 35 'page fault.*address 0x8' die=null &
one text 2 256M 35 'page fault.*error 0x3' die=text &
# Memory isn't empty after a restart: first full of ones, then as the start before left it. No archive either, which QEMU
# only says by leaving that place in memory as it was.
(tr '\0' '\001' < /dev/zero | head -c 134217728 > "$dir/ram"
export QEMU_MORE="${QEMU_MORE:-} -object memory-backend-file,id=ram,size=128M,mem-path=$dir/ram,share=on -machine memory-backend=ram"
one full-memory 2 128M 33 'free: 122 MiB' selftest; one used-memory 4 128M 33 'free: 122 MiB' selftest; rm "$dir/ram") &
one stack 2 256M 35 'double fault' die=stack &
# A restart ends QEMU with 0, and a kernel that only stops runs into the time limit.
PLAIN=1 one restart 2 256M 0 'bn_run' 'die=panic panic=1' &
PLAIN=1 one restart-without-a-clock 2 256M 0 'asked to' 'die=early panic=1' &
PLAIN=1 one restart-after-two-faults 2 256M 0 'bn_run' 'die=twice panic=1' &
wait
