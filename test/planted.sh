#!/bin/sh
# Tests the tests: plants one fault at a time in a copy of the kernel, and checks that test/programs.sh notices.
# Usage: test/planted.sh [fault...]
cd "$(dirname "$0")/.."
here=$(pwd)
all="getppid getuid exitstatus sleep readonly shortread sigmask cputime forkpid tcpreset"
[ $# -gt 0 ] || set -- $all
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
# file, what to look for as a fixed text, what to put there. Fails when the text isn't there, so an outdated fault shows.
plant() {
  python3 -I - "$1" "$2" "$3" <<'P'
import sys
path, old, new = sys.argv[1:]
text = open(path).read()
if text.count(old) != 1: sys.exit(f"the place for this fault is gone: {old}")
open(path, "w").write(text.replace(old, new))
P
}
try() {
  mkdir "$work/$1" && cp -r arch io kernel metal test tools ./*.blood "$work/$1"/ || return 1
  cd "$work/$1" || return 1
  k=kernel/syscall.blood
  case $1 in
    getppid) plant $k '110 => Hw.vr64(this_process() + R_PARENT_ID)' '110 => 4242' && only="truth";;
    getuid) plant $k '102 => Hw.r64(this_process() + R_UID)' '102 => 7' && only="truth";;
    exitstatus) plant $k 'process_exit((a & 0xff) << 8)' 'process_exit(0)' && only="truth";;
    sleep) plant $k '35 => sleep(a, b, false, false)?' '35 => 0' && only="truth";;
    readonly) plant kernel/space.blood '(write && a.prot & PROT_WRITE == 0)' 'false' && only="truth";;
    shortread) plant io/node.blood '    let left = smaller(b.left, size - at)' '    let left = smaller(smaller(b.left, size - at), 4095)' && only="truth";;
    sigmask) plant kernel/signal.blood '1 => was & (m ^ 0xffff_ffff_ffff_ffff)' '1 => was' && only="truth";;
    cputime) plant kernel/account.blood 'Hw.vw64(t + T_USER, Hw.r64(t + T_USER) + 1)' '{}' && only="truth";;
    tcpreset) plant io/tcp.blood '(unread || linger == 1)' 'false' && only="inet";;
    forkpid) plant kernel/process.blood 'Hw.w64(r + R_PARENT_ID, if parent == 0 { 0 } else { Hw.r64(parent + R_ID) })' 'Hw.w64(r + R_PARENT_ID, 1)' && only="truth";;
    *) echo "no such fault: $1"; false;;
  esac || { echo "FAIL $1 wasn't planted"; return; }
  if ! tools/build.sh > build.log 2>&1; then echo "FAIL $1: the kernel with it doesn't build"; tail -5 build.log; return; fi
  # Only now: Blood reads the whole folder while it builds, and links are not to its taste.
  ln -s "$here/out/programs.cpio" "$here/out/vmlinuz" out/
  if ONLY="$only" test/programs.sh > run.log 2>&1; then echo "FAIL $1 went unnoticed by: $only"; else echo "ok   $1 was noticed: $(grep -c '^FAIL' run.log) failed"; fi
}
# A few builds at a time: each takes some seconds of several processors.
n=0
for f in "$@"; do
  (try "$f") > "$work/$f.log" 2>&1 &
  n=$((n + 1)); [ $((n % 5)) != 0 ] || wait
done
wait
cat "$work"/*.log
! grep -q '^FAIL' "$work"/*.log
