#!/bin/sh
# Boots from a disk without any archive: a shell on ext4 makes itself writable, mounts, changes its root and goes back
# to read-only. bernel and Linux must print the same, and the disk must be clean afterwards. Needs a static busybox and
# out/vmlinuz.
cd "$(dirname "$0")/.."
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
r=$work/root; mkdir -p "$r/bin" "$r/dev" "$r/etc" "$r/tmp" "$r/mnt"; cp "$(command -v busybox)" "$r/bin/busybox"
for n in sh ls cat mount umount echo mkdir rm sync sort chroot pivot_root wc id tr stat sleep; do ln -s busybox "$r/bin/$n"; done
cat > "$r/etc/first" <<'S'
echo "a shell from the disk, $0"
echo x > /new || echo "the root is read-only"
mount -o remount,rw /dev/vda / && echo "writable now"
echo "kept" > /new && cat /new; ls -1 /dev/null /dev/vda; id -u; stat -c '%A %h' /etc
mkdir -p /mnt/t && mount -t tmpfs -o mode=700 none /mnt/t && stat -c %a /mnt/t && cp /bin/busybox /mnt/t/ && chroot /mnt/t /busybox echo "another root"
cd /mnt/t && mkdir old && pivot_root . old && /old/bin/ls -1d /busybox /old/etc && /old/bin/pivot_root /old /old/mnt/t; cd / ; ls -1d /etc /mnt/t/busybox
umount /mnt/t && echo "back"
i=0; while [ $i -lt 300 ]; do echo $i > /tmp/file$i; i=$((i+1)); done; ls /tmp | wc -l; cat /tmp/file29?
exec 9>> /tmp/open; mount -o remount,ro /dev/vda / 2>/dev/null || echo "not while a file is written"; exec 9>&-
mount -o remount,ro /dev/vda / && echo "read-only again"; echo y > /new2 || echo "it is"
echo "the end"; sleep 0.2
S
clean() { tr -d '\r' < "$1" | grep -avE '^\[[0-9 .]+(ms)?\]|^  (0x|free)|^bernel$|^$|SeaBIOS|iPXE|Booting from|Kernel panic|^---|end Kernel' | sed 's/\x1b[c\[][0-9;?]*[a-z]*//g'; }
fail=0
for k in bernel linux; do
  truncate -s 128M "$work/$k"; mkfs.ext4 -q -d "$r" "$work/$k"
  if [ $k = bernel ]; then DISK=$work/$k ARCHIVE='' CPUS=2 MEM=512M timeout 40 tools/run.sh root=/dev/vda init=/bin/sh -- /etc/first < /dev/null > "$work/$k.log" 2>&1; got=$?
  else DISK=$work/$k NO_ARCHIVE=' ' CPUS=2 MEM=512M timeout 40 tools/linux.sh none root=/dev/vda init=/bin/sh -- /etc/first < /dev/null > "$work/$k.log" 2>&1; fi
  clean "$work/$k.log" > "$work/$k.out"
  if e2fsck -fn "$work/$k" > "$work/$k.fsck" 2>&1 && ! dumpe2fs -h "$work/$k" 2> /dev/null | grep -q needs_recovery; then echo "ok   the disk after $k"; else echo "FAIL the disk after $k"; tail -8 "$work/$k.fsck"; fail=1; fi
done
if [ "$got" = 33 ] && grep -q 'the end' "$work/bernel.out" && diff "$work/bernel.out" "$work/linux.out" > "$work/diff"; then echo "ok   a root on a disk, the same as on Linux ($(wc -l < "$work/bernel.out") lines)"
else echo "FAIL a root on a disk: exit $got"; head -30 "$work/diff"; tail -15 "$work/bernel.log"; fail=1; fi
exit $fail
