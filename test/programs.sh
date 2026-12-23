#!/bin/sh
# Runs the programs of tools/archive.sh on bernel and checks what they print. Where out/vmlinuz is a Linux kernel,
# what the first group prints must also be the same as there.
cd "$(dirname "$0")/.."
export ARCHIVE=out/programs.cpio
dir=$(mktemp -d)
clean() { tr -d '\r' < "$1" | grep -avE '^\[[0-9 .]+(ms)?\]|^  (0x|free)|^bernel$|^$'; }
# name, processors, memory, exit status, text that must appear, command line
one() {
  CPUS=$2 MEM=$3 CPU_FLAGS=$CPU_FLAGS timeout 50 tools/run.sh settle $6 > "$dir/$1" 2>&1 < /dev/null
  got=$?
  if expr $got : "$4\$" > /dev/null && grep -qaE "$5" "$dir/$1" && ! grep -qaE 'NOT ENFORCED|not given back' "$dir/$1"; then echo "ok   $1"
  else echo "FAIL $1: exit $got, wanted $4 and /$5/"; grep -av ' to 0x' "$dir/$1" | tail -12; fi
}
one hello 2 512M 33 'hello from /hello' init=/hello &
one memory 2 512M 33 'arch_prctl' init=/memory &
one files 2 512M 33 'sleep badly' init=/files &
one paths 2 512M 33 'twice: -1' init=/paths &
one mounts 2 512M 33 'in: 0' init=/mounts &
one unix 4 1G 33 'busy server, wrong: 0' init=/unix &
one pages 2 512M 33 'pages test: wrong 0' 'init=/hello test=pages' &
one maps 2 512M 33 'give all back' init=/maps &
one process 2 512M 33 'orphan comes to the first: 1' init=/process &
one threads 4 1G 33 'busy thread: 9' init=/threads &
one terminal 2 512M 33 '^done' init=/terminal &
one events 4 512M 33 '^done' init=/events &
one honest 2 1G 33 '^done' init=/honest &
one first 2 512M 33 'the year is known' 'init=/first.sh -- a b' &
one shell 2 512M 33 'the end' 'init=/bin/sh -- /script.sh a b' &
if [ -r out/vmlinuz ]; then
  for p in hello memory files paths mounts unix process threads maps terminal events honest; do
    CPUS=2 timeout 50 tools/linux.sh $p > "$dir/linux-$p" 2>&1 < /dev/null &
  done
  CPUS=2 timeout 50 tools/linux.sh bin/sh -- /script.sh a b > "$dir/linux-shell" 2>&1 < /dev/null &
  CPUS=2 timeout 50 tools/linux.sh first.sh -- a b > "$dir/linux-first" 2>&1 < /dev/null &
fi
wait
if CPUS=2 timeout 50 test/typing.py tools/run.sh init=/bin/sh > "$dir/typing"; then echo 'ok   typing'; else echo 'FAIL typing'; tail -20 "$dir/typing"; fi &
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
one gs 4 512M 33 'gs program done, 0 bad' 'init=gs everywhere runs=3' &
one step 4 512M 35 'program killed: debug trap' 'init=step everywhere runs=3' &
one missing 1 256M 35 'error 2' init=nothing &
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
wait
one kernel-threads-16 16 8G 33 "wrong 0" "threads=5 init=hello"
one crowded 4 2G 33 'programs finished: 400' 'init=files runs=400 at-once=40' &
one crowded-processes 4 2G 33 'programs finished: 60' 'init=/process runs=60 at-once=12' &
one crowded-threads 6 2G 33 'programs finished: 30' 'init=/threads-glibc runs=30 at-once=6' &
wait
one unix-crowded 16 4G 33 'programs finished: 48' 'init=/unix runs=48 at-once=12'
one names 16 4G 33 'something wrong 0' 'init=/names -- 5'
one everywhere 16 8G 33 'programs finished: 160' 'init=memory everywhere runs=10'
one glibc-everywhere 16 8G 33 'programs finished: 1600' 'init=glibc everywhere runs=100'
one shells 16 8G 33 'programs finished: 160' 'init=/bin/sh everywhere runs=10 -- /script.sh a b'
one threads-everywhere 16 8G 33 'programs finished: 48' 'init=/threads everywhere runs=3'
if [ -r out/vmlinuz ]; then
  for p in hello memory files paths mounts unix process threads maps terminal events honest shell first; do
    clean "$dir/$p" > "$dir/a"; clean "$dir/linux-$p" > "$dir/b"
    if [ -s "$dir/b" ] && diff -a "$dir/a" "$dir/b" > "$dir/diff"; then echo "ok   $p prints the same as on Linux ($(wc -l < "$dir/a") lines)"
    else echo "FAIL $p differs from Linux"; head -20 "$dir/diff"; fi
  done
fi
[ -r out/vmlinuz ] && command -v busybox > /dev/null && test/root.sh
