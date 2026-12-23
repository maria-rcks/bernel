#!/bin/sh
# Runs the programs of tools/archive.sh on bernel and checks what they print. Where out/vmlinuz is a Linux kernel,
# the output of hello, memory and files must also be the same as there.
cd "$(dirname "$0")/.."
export ARCHIVE=out/programs.cpio
dir=$(mktemp -d)
clean() { tr -d '\r' < "$1" | grep -avE '^\[[0-9 .]+(ms)?\]|^  (0x|free)|^bernel$|^$'; }
# name, processors, memory, exit status, text that must appear, command line
one() {
  CPUS=$2 MEM=$3 CPU_FLAGS=$CPU_FLAGS timeout 50 tools/run.sh $6 > "$dir/$1" 2>&1 < /dev/null
  got=$?
  if expr $got : "$4\$" > /dev/null && grep -qaE "$5" "$dir/$1" && ! grep -qaE 'NOT ENFORCED|not given back' "$dir/$1"; then echo "ok   $1"
  else echo "FAIL $1: exit $got, wanted $4 and /$5/"; grep -av ' to 0x' "$dir/$1" | tail -12; fi
}
one hello 2 512M 33 'hello from /hello' init=/hello &
one memory 2 512M 33 'arch_prctl' init=/memory &
one files 2 512M 33 'sleep badly' init=/files &
one glibc 2 512M 33 'hello from glibc' init=glibc &
one pie 2 512M 33 'hello from pie' init=pie &
[ -r out/vmlinuz ] && for p in hello memory files; do
  CPUS=2 timeout 50 tools/linux.sh $p > "$dir/linux-$p" 2>&1 < /dev/null &
done
one gs 4 512M 33 'gs program done, 0 bad' 'init=gs everywhere runs=3' &
one step 4 512M 35 'program killed: debug trap' 'init=step everywhere runs=3' &
# blibc, bernel's own C library, where out/blibc holds a build of it. Also on a processor without FSGSBASE.
if [ -r out/blibc/lib/libc.a ]; then
  one blibc 2 512M 33 'hello from /blibc' init=/blibc &
  CPU_FLAGS=,-fsgsbase one blibc-arch-prctl 2 512M 33 'hello from /blibc' init=/blibc &
fi
CPU_FLAGS=,-fsgsbase one no-fsgsbase 2 512M 33 'hello from /glibc' init=/glibc &
one missing 1 256M 35 'error 2' init=nothing &
wait
n=0; for why in 'page fault' 'page fault' 'page fault' 'page fault' 'page fault' 'page fault' 'protection fault' 'unexpected trap|page fault'; do
  n=$((n + 1)); one rule$n 1 256M 35 "program killed: ($why)" init=rule$n &
done
wait
# The kernel's own fuzzers, with a frame count before and after, and random calls from programs.
one fuzz 6 1G 33 'still loaded [1-9]' "fuzz=8 seed=$(date +%s | tail -c 6) init=hello" &
one fuzz-calls 6 1G '3[35]' 'programs finished: 600' 'init=fuzz everywhere runs=100' &
wait
one threads 6 1G 33 "wrong 0" "threads=6 init=hello" &
wait
one threads-16 16 8G 33 "wrong 0" "threads=8 init=hello"
one crowded 4 2G 33 "programs finished: 400" "init=files runs=400 at-once=40"
one everywhere 16 8G 33 'programs finished: 160' "init=memory everywhere runs=10"
one glibc-everywhere 16 8G 33 'programs finished: 1600' "init=glibc everywhere runs=100"
if [ -r out/vmlinuz ]; then
  for p in hello memory files; do
    clean "$dir/$p" > "$dir/a"; clean "$dir/linux-$p" > "$dir/b"
    if [ -s "$dir/b" ] && diff -a "$dir/a" "$dir/b" > "$dir/diff"; then echo "ok   $p prints the same as on Linux ($(wc -l < "$dir/a") lines)"
    else echo "FAIL $p differs from Linux"; head -20 "$dir/diff"; fi
  done
fi
