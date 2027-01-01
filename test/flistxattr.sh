#!/bin/sh
# What flistxattr answers while extended attributes don't work: nothing for a file without any, a refusal for one that has some.
# Build out/bernel with tools/build.sh first. Only the guest mounts the image.
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export LC_ALL=C ARCHIVE="$work/initrd" DISK="$work/disk" MEM=128M CPUS=1
musl-gcc -O2 -static test/programs/flistxattr.c -o "$work/probe"
(cd "$work"; echo probe | cpio --quiet -o -H newc) > "$ARCHIVE"
truncate -s 64M "$DISK"
mke2fs -q -t ext4 -b 4096 -I 256 "$DISK"
printf 'old\n' > "$work/data"
printf 'abc' > "$work/inline"
printf '%01024d' 0 > "$work/external"
for name in plain inline external; do
    debugfs -w -R "write $work/data /$name" "$DISK" >/dev/null
done
for name in inline external; do
    debugfs -w -R "ea_set -f $work/$name /$name user.test" "$DISK"
done
# The small value must live in the inode, the large one in a separate block.
debugfs -R 'stat /inline' "$DISK" | grep -q '^File ACL: 0$'
debugfs -R 'stat /external' "$DISK" | grep -q '^File ACL: [1-9]'
check_values() {
    for name in inline external; do
        debugfs -R "ea_get -f $work/value /$name user.test" "$DISK"
        cmp "$work/$name" "$work/value"
    done
}
check_values
rc=0
timeout 30 tools/run.sh settle init=/probe </dev/null > "$work/log" 2>&1 || rc=$?
if [ "$rc" != 33 ] || ! grep -q 'flistxattr checks passed' "$work/log" || grep -q 'not given back' "$work/log"; then
    cat "$work/log"
    exit 1
fi
check_values
e2fsck -fn "$DISK"
echo 'ok   flistxattr without attributes'
