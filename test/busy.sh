#!/bin/sh
# A disk that is made read-only, let go and mounted again while programs work on it, on bernel and on Linux: see
# test/programs/busy.c. The disk must be clean afterwards. Needs e2fsprogs.
cd "$(dirname "$0")/.."
work=$(mktemp -d -p "${TMPDIR:-/dev/shm}"); trap 'rm -rf "$work"' EXIT
export ARCHIVE=${ARCHIVE:-out/programs.cpio} MEM=2G CPUS=${CPUS:-4}
one() {
  truncate -s 1G "$work/$1"; mkfs.ext4 -q -b 4096 "$work/$1"
  if [ "$1" = bernel ]; then DISK=$work/$1 timeout 60 tools/run.sh quiet init=/busy; else DISK=$work/$1 timeout 60 tools/linux.sh busy; fi < /dev/null 2>&1 | tr -d '\r' | grep -avE '^\[[0-9 .]+(ms)?\]|^  (0x|free)|^bernel$|^$' > "$work/$1.out"
  if e2fsck -fn "$work/$1" > "$work/$1.fsck" 2>&1; then echo "the disk is clean" >> "$work/$1.out"; else tail -n 8 "$work/$1.fsck" >> "$work/$1.out"; fi
}
# One that began as ext3, whose journal has no extents either.
old() {
  mkdir "$work/files"; head -c 8192 /dev/zero | tr '\0' x > "$work/files/from then"
  truncate -s 200M "$work/old"; mkfs.ext4 -q -b 4096 -O ^extents,^64bit,^metadata_csum -d "$work/files" "$work/old" && tune2fs -O extents "$work/old" > /dev/null
  DISK=$work/old timeout 40 tools/run.sh quiet init=/busy -- old < /dev/null 2>&1 | tr -d '\r' | grep -avE '^\[' > "$work/old.out"
  e2fsck -fn "$work/old" > "$work/old.fsck" 2>&1 && echo "the disk is clean" >> "$work/old.out"
}
one bernel & one linux & old & wait
bad=0
if [ "$(sed 's/  */ /g' "$work/old.out" | tr '\n' ';')" = 'mount fine;read: right;cut Read-only file system;it has 8192 bytes;a new name Read-only file system;still writable: 1;umount fine;old ends;the disk is clean;' ]; then echo "ok   a disk from ext3"; else echo "FAIL a disk from ext3"; cat "$work/old.out"; bad=1; fi
if diff "$work/bernel.out" "$work/linux.out" && grep -q '^busy ends' "$work/linux.out" && grep -q '^the disk is clean' "$work/bernel.out"; then echo "ok   a disk that is busy ($(wc -l < "$work/linux.out") lines)"; else echo "FAIL a disk that is busy: < bernel, > Linux"; cat "$work/linux.out"; bad=1; fi
exit $bad
