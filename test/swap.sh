#!/bin/sh
# Only the disposable guest activates swap. Build out/bernel with tools/build.sh first.
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
musl-gcc -O2 -static test/programs/swap.c -o "$work/probe"
(cd "$work"; echo probe | cpio --quiet -o -H newc) > "$work/initrd"
export ARCHIVE="$work/initrd" MEM=128M CPUS=2 DISK="$work/disk"
truncate -s 96M "$DISK"
run_guest() {
    rc=0
    timeout 90 tools/run.sh settle init=/probe -- "$1" < /dev/null > "$work/log" 2>&1 || rc=$?
    if [ "$rc" != 33 ] || ! grep -aq "$2" "$work/log"; then
        cat "$work/log"
        exit 1
    fi
    echo "ok   $2"
}
run_guest bad 'header refused'
chmod 600 "$DISK"
mkswap -q "$DISK"
run_guest pressure 'swap round trip passed'
run_guest group 'group round trip passed'
run_guest limited 'limit kept'
run_guest near 'room under a limit kept'
run_guest squeezed 'six pages at once'
run_guest back 'a group with a limit keeps no copies'
run_guest crowd 'copies make room'
run_guest contend12 'copies make room'
run_guest full 'a group with a limit beside a full disk'
truncate -s 160M "$work/files"
(export QEMU_MORE="${QEMU_MORE:-} -drive file=$work/files,format=raw,if=virtio"; run_guest filesonly 'files go without a disk'; run_guest ways 'files go for everything that needs memory')
run_guest leave12 'the disk goes while pages change'
CPUS=16 run_guest leave12 'the disk goes while pages change'
# Room for a copy of every page, or most would give up theirs.
truncate -s 256M "$DISK"
mkswap -q "$DISK"
run_guest kept 'unchanged pages stay on the disk'
truncate -s 96M "$DISK"
mkswap -q "$DISK"
# Reject a valid signature with a last page beyond the device.
truncate -s 64M "$DISK"
run_guest bad 'header refused'
truncate -s 96M "$DISK"
image=$DISK
unset DISK
base=${QEMU_MORE:-}
for op in write read; do
    printf '[inject-error]\nevent = "%s_aio"\nerrno = "5"\nonce = "off"\n' "$op" > "$work/errors"
    echo "iotype = \"$op\"" >> "$work/errors"
    # Leave the header and the partition scan readable. Block one starts at sector eight.
    if [ "$op" = read ]; then echo 'sector = "8"' >> "$work/errors"; fi
    export QEMU_MORE="$base -drive file.driver=blkdebug,file.config=$work/errors,file.image.driver=file,file.image.filename=$image,format=raw,if=virtio,werror=report,rerror=report"
    if [ "$op" = read ]; then run_guest read 'failed read signalled'
    else run_guest write 'failed writes rolled back'; fi
done
# Several places that can't be read, in the middle of what is read at once.
for sector in 8 8000 40000; do printf '[inject-error]\nevent = "read_aio"\nerrno = "5"\nonce = "off"\niotype = "read"\nsector = "%s"\n' $sector; done > "$work/errors"
for n in 2 16; do CPUS=$n run_guest broken 'only what was lost is an error'; done
