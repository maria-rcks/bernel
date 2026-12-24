#!/bin/sh
# A control group with 20 MiB works with a file of 60 MiB on ext4, and one beside it must not lose anything: see
# test/programs/pressure.c. Before that, writes stop half way, which Linux must do the same. The disk must be clean
# afterwards.
cd "$(dirname "$0")/.."
work=$(mktemp -d -p "${TMPDIR:-/dev/shm}"); trap 'rm -rf "$work"' EXIT; fail=0
export ARCHIVE=${ARCHIVE:-out/programs.cpio} MEM=1G CPUS=${CPUS:-4}
for k in bernel linux; do
  truncate -s 600M "$work/$k"; mkfs.ext4 -q -b 4096 "$work/$k"
  if [ $k = bernel ]; then DISK=$work/$k timeout 90 tools/run.sh settle init=/pressure < /dev/null > "$work/$k.log" 2>&1; [ $? = 33 ] || { echo "FAIL pressure: bernel didn't end well"; grep -av ' to 0x' "$work/$k.log" | tail -12; fail=1; }
  else DISK=$work/$k timeout 200 tools/linux.sh pressure < /dev/null > "$work/$k.log" 2>&1; fi
  tr -d '\r' < "$work/$k.log" | grep -avE '^\[[0-9 .]+(ms)?\]|^  (0x|free)|^bernel$|^$' > "$work/$k.out"
  if e2fsck -fn "$work/$k" > "$work/$k.fsck" 2>&1; then echo "ok   the disk after $k"; else echo "FAIL the disk after $k"; tail -8 "$work/$k.fsck"; fail=1; fi
  rm -f "$work/$k"
done
# Linux 7.0.0-56 ends programs in the tight group about every time, for lack of room, and 7.0.0-44 hardly ever did. So
# what is right is in test/expected, and of the lines about the group Linux is asked nothing.
halves() { grep -E '^(writes (from|to)|full|a file)' "$1"; }
if diff "$work/bernel.out" test/expected/pressure; then echo "ok   a group at its limit ($(wc -l < test/expected/pressure) lines)"; else echo "FAIL a group at its limit"; fail=1; fi
if [ "$(halves "$work/linux.out" | wc -l)" = 5 ] && [ "$(halves "$work/linux.out")" = "$(halves test/expected/pressure)" ]; then echo "ok   writes that stop half way, the same on Linux"; else echo "FAIL writes that stop half way: Linux says"; halves "$work/linux.out"; fail=1; fi
exit $fail
