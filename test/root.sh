#!/bin/sh
# Boots from a disk without any archive, and from a partition by its name and by its id: a shell on ext4 makes itself
# writable, mounts, changes its root and goes back to read-only. bernel and Linux must print the same, and the disk must be clean afterwards. Needs a static busybox and
# out/vmlinuz.
cd "$(dirname "$0")/.."
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
r=$work/root; mkdir -p "$r/bin" "$r/dev" "$r/etc" "$r/tmp" "$r/mnt"; cp "$(command -v busybox)" "$r/bin/busybox"
for n in sh ls cat mount umount echo mkdir rm sync sort chroot pivot_root wc id tr stat sleep blockdev grep dd; do ln -s busybox "$r/bin/$n"; done
cat > "$r/etc/first" <<'S'
on=$(cat /etc/on)
echo "a shell from the disk, $0"
echo x > /new || echo "the root is read-only"
mount -o remount,rw $on / && echo "writable now"
echo "kept" > /new && cat /new; stat -c '%b blocks' /new; ls -1 /dev/null /dev/vd*; blockdev --getsize64 $on; blockdev --rereadpt /dev/vda; for at in $(($(blockdev --getsize64 $on) / 4096)) 99999999; do dd if=/dev/zero of=$on bs=4096 seek=$at count=1 2>&1 | grep -v records; done; id -u; stat -c '%A %h' /etc
mkdir -p /mnt/t && mount -t tmpfs -o mode=700 none /mnt/t && stat -c %a /mnt/t && cp /bin/busybox /mnt/t/ && chroot /mnt/t /busybox echo "another root"
cd /mnt/t && mkdir old && pivot_root . old && /old/bin/ls -1d /busybox /old/etc && /old/bin/pivot_root /old /old/mnt/t; cd / ; ls -1d /etc /mnt/t/busybox
umount /mnt/t && echo "back"
i=0; while [ $i -lt 300 ]; do echo $i > /tmp/file$i; i=$((i+1)); done; ls /tmp | wc -l; cat /tmp/file29?
exec 9>> /tmp/open; mount -o remount,ro $on / 2>/dev/null || echo "not while a file is written"; exec 9>&-
mount -o remount,ro $on / && echo "read-only again"; echo y > /new2 || echo "it is"
echo "the end"; sleep 0.2
S
clean() { tr -d '\r' < "$1" | grep -avE '^\[[0-9 .]+(ms)?\]|^  (0x|free)|^bernel$|^$|SeaBIOS|iPXE|Booting from|Kernel panic|^---|end Kernel' | sed 's/\x1b[c\[][0-9;?]*[a-z]*//g'; }
fail=0
# where the root is, what names it, and the table of the disk
try() {
  on=$1 root=$2 table=$3 w=$work/$4; mkdir "$w"; echo "$on" > "$r/etc/on"; truncate -s 126M "$w/fs"; mkfs.ext4 -q -d "$r" "$w/fs"
  for k in bernel linux; do
    if [ -n "$table" ]; then truncate -s 192M "$w/$k"; printf "$table" | sfdisk -q "$w/$k"; dd if="$w/fs" of="$w/$k" bs=1M seek=33 conv=notrunc status=none; else cp "$w/fs" "$w/$k"; fi
    if [ $k = bernel ]; then DISK=$w/$k ARCHIVE='' CPUS=2 MEM=512M timeout 40 tools/run.sh "root=$root" init=/bin/sh -- /etc/first < /dev/null > "$w/$k.log" 2>&1; got=$?
    else DISK=$w/$k NO_ARCHIVE=' ' CPUS=2 MEM=512M timeout 40 tools/linux.sh none "root=$root" init=/bin/sh -- /etc/first < /dev/null > "$w/$k.log" 2>&1; fi
    clean "$w/$k.log" > "$w/$k.out"
    if [ -n "$table" ]; then dd if="$w/$k" of="$w/$k.fs" bs=1M skip=33 count=126 status=none; else mv "$w/$k" "$w/$k.fs"; fi
    if e2fsck -fn "$w/$k.fs" > "$w/$k.fsck" 2>&1 && ! dumpe2fs -h "$w/$k.fs" 2> /dev/null | grep -q needs_recovery; then echo "ok   the disk after $k, $4"; else echo "FAIL the disk after $k, $4"; tail -8 "$w/$k.fsck"; fail=1; fi
  done
  if [ "$got" = 33 ] && grep -q 'the end' "$w/bernel.out" && diff "$w/bernel.out" "$w/linux.out" > "$w/diff"; then echo "ok   a root on $4, the same as on Linux ($(wc -l < "$w/bernel.out") lines)"
  else echo "FAIL a root on $4: exit $got"; head -30 "$w/diff"; tail -15 "$w/bernel.log"; fail=1; fi
}
id=0a1b2c3d-4e5f-6071-8293-a4b5c6d7e8f9
try /dev/vda /dev/vda '' 'a disk'
try /dev/vda2 "PARTUUID=$id" "label: gpt\nstart=1MiB, size=32MiB\nstart=33MiB, size=126MiB, uuid=$id\nstart=159MiB, size=9MiB\n" 'a GPT'
try /dev/vda5 /dev/vda5 'label: dos\nstart=1MiB, size=8MiB\nstart=9MiB, size=170MiB, type=5\nstart=33MiB, size=126MiB\n' 'an MBR'
exit $fail
