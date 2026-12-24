#!/bin/sh
# A disk that refuses to write one block of one file, on bernel and on Linux: the calls that make files safe must say so,
# see test/programs/lost.c. Needs e2fsprogs.
cd "$(dirname "$0")/.."
work=$(mktemp -d -p "${TMPDIR:-/dev/shm}"); trap 'rm -rf "$work"' EXIT
export ARCHIVE=${ARCHIVE:-out/programs.cpio} MEM=1G CPUS=2
mkdir "$work/files"; head -c 16384 /dev/zero | tr '\0' x > "$work/files/bad"
one() {
  truncate -s 100M "$work/$1"; mkfs.ext4 -q -b 4096 -d "$work/files" "$work/$1"
  at=$(debugfs -R 'bmap /bad 0' "$work/$1" 2> /dev/null)
  printf '[inject-error]\nevent = "write_aio"\nerrno = "5"\nonce = "off"\nsector = "%s"\n' $((at * 8)) > "$work/$1.conf"
  export QEMU_MORE="-drive file.driver=blkdebug,file.config=$work/$1.conf,file.image.driver=file,file.image.filename=$work/$1,format=raw,if=none,id=disk,werror=report,rerror=report -device virtio-blk-pci,drive=disk"
  if [ "$1" = bernel ]; then timeout 40 tools/run.sh quiet init=/lost; else timeout 60 tools/linux.sh lost; fi < /dev/null 2>&1 | tr -d '\r' | grep -aE ' (fine|I/O error)$|panic|^lost ends' > "$work/$1.out"
}
one bernel & one linux & wait
if diff "$work/bernel.out" "$work/linux.out" && grep -q '^lost ends' "$work/linux.out"; then echo "ok   a block that can't be written ($(wc -l < "$work/linux.out") lines)"; else echo "FAIL a block that can't be written: < bernel, > Linux"; cat "$work/linux.out"; exit 1; fi
