#!/bin/sh
# Runs the programs of tools/archive.sh on bernel and checks what they print, and ends with an error if anything failed.
#
# What a program of the first group must print is in test/expected, taken from Linux by tools/expect.sh. bernel is always
# compared with that. A Linux kernel at out/vmlinuz is compared with it too, so a wrong expectation shows; without one
# the run fails. test/planted.sh plants faults in the kernel and checks that this script finds them.
#
# ONLY="name name" runs just the comparison of these programs.
cd "$(dirname "$0")/.."
export ARCHIVE=out/programs.cpio
dir=$(mktemp -d)
. test/same.sh
fail() { echo "FAIL $*"; echo "$*" >> "$dir/failed"; }
end() { if [ -s "$dir/failed" ]; then echo "$(wc -l < "$dir/failed") failed"; exit 1; fi; echo "all fine"; exit 0; }
# name, processors, memory, exit status, text that must appear, command line
one() {
  CPUS=$2 MEM=$3 CPU_FLAGS=$CPU_FLAGS timeout 50 tools/run.sh settle $6 > "$dir/$1" 2>&1 < /dev/null
  got=$?
  if expr $got : "$4\$" > /dev/null && grep -qaE "$5" "$dir/$1" && ! grep -qaE 'NOT ENFORCED|not given back' "$dir/$1"; then echo "ok   $1"
  else fail "$1: exit $got, wanted $4 and /$5/"; grep -av ' to 0x' "$dir/$1" | tail -12; fi
}
one pages 2 512M 33 'pages test: wrong 0' 'init=/hello test=pages' &
# Five at a time on both kernels: on a crowded machine even Linux is late with what it should do soon.
n=0
for p in ${ONLY:-$SAME}; do
  n=$((n + 1)); [ $((n % 5)) != 0 ] || wait
  (run_bernel "$p" > "$dir/$p" 2>&1 < /dev/null; echo $? > "$dir/$p.exit") &
  if [ -r out/vmlinuz ]; then (run_linux "$p" > "$dir/linux-$p" 2>&1 < /dev/null; echo $? > "$dir/linux-$p.exit") & fi
done
wait
[ -r out/vmlinuz ] || fail "there is no Linux kernel at out/vmlinuz to compare with"
for p in ${ONLY:-$SAME}; do
  clean "$dir/$p" > "$dir/a"
  if [ "$(cat "$dir/$p.exit")" != 33 ] || grep -qa 'not given back' "$dir/$p"; then fail "$p: exit $(cat "$dir/$p.exit"), wanted 33"; grep -a 'panic\|not given' "$dir/$p"
  elif [ ! -s "test/expected/$p" ]; then fail "$p: nothing in test/expected"
  elif diff -a "$dir/a" "test/expected/$p" > "$dir/diff"; then echo "ok   $p prints what it must ($(wc -l < "$dir/a") lines)"
  else fail "$p prints something else"; head -20 "$dir/diff"; fi
  if [ -r out/vmlinuz ]; then
    clean "$dir/linux-$p" > "$dir/b"
    if [ "$(cat "$dir/linux-$p.exit")" != 0 ]; then fail "$p: Linux ended with $(cat "$dir/linux-$p.exit")"; tail -3 "$dir/linux-$p"
    elif diff -a "$dir/b" "test/expected/$p" > "$dir/diff"; then echo "ok   $p does the same on Linux"
    else fail "$p prints something else on Linux: is test/expected right?"; head -20 "$dir/diff"; fi
  fi
done
[ -z "$ONLY" ] || end
one frames 1 128M 33 'frame batches passed' 'init=/frames'
if CPUS=2 timeout 50 test/typing.py tools/run.sh init=/bin/sh > "$dir/typing"; then echo 'ok   typing'; else fail typing; tail -20 "$dir/typing"; fi &
one glibc 2 512M 33 'hello from glibc' init=glibc &
one threads-glibc 4 1G 33 'busy thread: 9' init=/threads-glibc &
one dynamic 2 512M 33 'hello from /dynamic' init=/dynamic &
one dynamic-threads 4 1G 33 'busy thread: 9' init=/dynamic-threads &
one pie 2 512M 33 'hello from pie' init=pie &
# blibc, bernel's own C library, where out/blibc holds a build of it. Also on a processor without FSGSBASE.
if [ -r out/blibc/lib/libc.a ]; then
  one blibc 2 512M 33 'hello from /blibc' init=/blibc &
  CPU_FLAGS=,-fsgsbase one blibc-arch-prctl 2 512M 33 'hello from /blibc' init=/blibc &
fi
CPU_FLAGS=,-fsgsbase one no-fsgsbase 2 512M 33 'busy thread: 9' init=/threads-glibc &
# Processors that clear memory ahead and are idle all the same, and the older interrupt controller, whose commands are two writes
# (KVM's one call for several processors would hide that).
one sched-fresh 6 3G 33 'fills memory 0, alone 0, fresh memory wasn.t empty 0' 'init=/sched -- fresh' &
CPU_FLAGS=,-x2apic,-kvm-pv-ipi,-kvm-pv-tlb-flush one threads-old-apic 8 1G 33 'often 1, an old one seen 0, bad 0' init=/threads &
one gs 4 512M 33 'gs program done, 0 bad' 'init=gs everywhere runs=3' &
one harm-everywhere 8 2G 33 'the kernel is still there' init=/harm &
one step 4 512M 35 'program killed: debug trap' 'init=step everywhere runs=3' &
one missing 1 256M 35 'error 2' init=nothing &
# Threads that never give way, with and without interrupts.
one stuck 2 256M 35 'kept the processor for 8 seconds' 'init=/hello die=stuck' &
one deaf 2 256M 35 'took no interrupts for 8 seconds' 'init=/hello die=deaf' &
wait
n=0; for why in 'page fault' 'page fault' 'page fault' 'page fault' 'page fault' 'page fault' 'protection fault' 'unexpected trap|page fault'; do
  n=$((n + 1)); one rule$n 1 256M 35 "program killed: ($why)" init=rule$n &
done
wait
# The kernel's own fuzzers, with a frame count before and after, and random calls from programs.
one fuzz 6 1G 33 'still loaded [1-9]' "fuzz=4 seed=$(date +%s | tail -c 6) init=hello" &
one fuzz-calls 6 2G '3[35]' 'programs finished: 600' 'init=fuzz everywhere runs=100' &
wait
one kernel-threads 6 1G 33 "wrong 0" "threads=4 init=hello" &
(test/exchange.sh 2 > "$dir/exchange" 2>&1 || echo "FAIL exchange" >> "$dir/exchange"; cat "$dir/exchange") &
wait
one kernel-threads-16 16 8G 33 "wrong 0" "threads=5 init=hello"
one crowded 4 2G 33 'programs finished: 400' 'init=files runs=400 at-once=40' &
one crowded-processes 4 2G 33 'programs finished: 60' 'init=/process runs=60 at-once=12' &
one crowded-threads 6 2G 33 'programs finished: 30' 'init=/threads-glibc runs=30 at-once=6' &
wait
one unix-crowded 16 4G 33 'programs finished: 48' 'init=/unix runs=48 at-once=12'
# Small writes of counted bytes, and threads that close, replace and use the same descriptors: on few processors and on many.
one unix-bytes 2 1G 33 'missing 0, wrong 0' 'init=/unix -- bytes 5 8' &
one unix-bytes-16 16 2G 33 'missing 0, wrong 0' 'init=/unix -- bytes 5 16'
wait
for n in 2 16; do one shared-descriptors-$n $n 2G 33 'share done' 'init=/threads -- share 8 1 24'; done
one inet-crowded 16 4G 33 'programs finished: 1$' 'init=/inet -- streams' &
one inet-rough 4 2G 33 'short ones, wrong: 0' 'init=/inet net=rough -- rough' &
one inet-hostile 6 2G 33 'still here' 'init=/inet net=hostile -- hostile' &
wait
one names 16 4G 33 'something wrong 0' 'init=/names -- 5'
one everywhere 16 8G 33 'programs finished: 160' 'init=memory everywhere runs=10'
one glibc-everywhere 16 8G 33 'programs finished: 1600' 'init=glibc everywhere runs=100'
one shells 16 8G 33 'programs finished: 160' 'init=/bin/sh everywhere runs=10 -- /script.sh a b'
one threads-everywhere 16 8G 33 'programs finished: 48' 'init=/threads everywhere runs=3'
# A root on a disk, and one disk that goes back and forth between the two kernels. Both judge themselves.
(test/root.sh > "$dir/root" 2>&1 || echo "FAIL root" >> "$dir/root"; cat "$dir/root") &
# Two machines on a cable, bernel and Linux in every combination, and one that gets damaged frames.
(test/wire.sh > "$dir/wire" 2>&1 || echo "FAIL wire" >> "$dir/wire"; cat "$dir/wire") &
(test/dhcp.sh > "$dir/dhcp" 2>&1 || echo "FAIL dhcp" >> "$dir/dhcp"; cat "$dir/dhcp") &
(test/pressure.sh > "$dir/pressure" 2>&1 || echo "FAIL pressure" >> "$dir/pressure"; cat "$dir/pressure") &
(test/lost.sh > "$dir/lost" 2>&1 || echo "FAIL lost" >> "$dir/lost"; cat "$dir/lost") &
(test/busy.sh > "$dir/busy" 2>&1 || echo "FAIL busy" >> "$dir/busy"; cat "$dir/busy") &
(test/tables.sh > "$dir/tables" 2>&1 || echo "FAIL tables" >> "$dir/tables"; cat "$dir/tables") &
# A few seconds of damaged disks. Finding something new takes hours on another machine, but what was fixed stays fixed.
(AIM=1 test/fuzzdisk.sh 15 > "$dir/fuzzdisk" 2>&1 || echo "FAIL fuzzdisk" >> "$dir/fuzzdisk"; cat "$dir/fuzzdisk") &
(test/wire.sh hostile > "$dir/damage" 2>&1 || echo "FAIL damage" >> "$dir/damage"; cat "$dir/damage") &
wait
cat "$dir/root" "$dir/exchange" "$dir/wire" "$dir/damage" "$dir/dhcp" "$dir/pressure" "$dir/lost" "$dir/busy" "$dir/tables" "$dir/fuzzdisk" | grep '^FAIL' >> "$dir/failed"
# The kernel with faults planted in it, to see that all this would notice.
if test/planted.sh > "$dir/planted"; then cat "$dir/planted"; else cat "$dir/planted"; echo planted >> "$dir/failed"; fi
end
