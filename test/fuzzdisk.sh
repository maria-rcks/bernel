#!/bin/sh
# Runs test/programs/fuzzdisk.c on several disks at once: with and without checksums, cleanly unmounted and with a
# journal to recover. Fails when the kernel stops, hangs, or doesn't give back all memory. Needs root to fill the disks.
# To repeat a failure: IMAGE=(the disk it saved) test/fuzzdisk.sh 10 SEED ROUND
# Usage: test/fuzzdisk.sh [seconds] [seed] [first round]
cd "$(dirname "$0")/.."
seconds=${1:-40} seed=${2:-$(date +%s)} first=${3:-0}
work=$(mktemp -d /dev/shm/fuzzdisk.XXXXXX); trap 'rm -rf "$work"' EXIT
mkdir "$work/root" "$work/at"; musl-gcc -static -O2 -w -o "$work/root/fuzzdisk" test/programs/fuzzdisk.c
(cd "$work/root" && ls | cpio --quiet -o -H newc) > "$work/root.cpio"
fill() { # a bit of everything, written by Linux
  sudo sh -c "cd $1 && mkdir -p a/b/c many && for i in \$(seq 400); do echo \$i > \"many/a name of some length \$i\"; done
    head -c 300000 /dev/urandom > big; echo short > a/short; ln -s a/short link; ln -s /$(printf 'x%.0s' $(seq 200)) long; ln a/short a/b/other
    for i in \$(seq 0 2 1200); do dd if=/dev/urandom of=holes bs=4096 count=1 seek=\$i conv=notrunc status=none; done
    truncate -s 5000000 empty; fallocate -l 200000 later; mknod dev c 1 3; mkfifo pipe; setfattr -n user.x -v $(printf 'y%.0s' $(seq 900)) big 2>/dev/null; sync"
}
n=0
for kind in 'plain ^metadata_csum' 'plain metadata_csum' 'cut ^metadata_csum' 'cut metadata_csum'; do
  n=$((n + 1)) d=$work/$n; truncate -s 24M "$d.new"; mkfs.ext4 -q -b 4096 -I 256 -N 2048 -J size=4 -O "${kind#* }" "$d.new"
  sudo mount -o loop "$d.new" "$work/at"; fill "$work/at"
  if [ "${kind% *}" = cut ]; then
    # As a power cut leaves it: copied while still mounted, with the last changes only in the journal.
    sudo sh -c "cd $work/at && mv many moved && rm big && mkdir last && echo x > last/x && sync -f . "; cp "$d.new" "$d"; sudo umount "$work/at"
  else sudo umount "$work/at"; cp "$d.new" "$d"; fi
done
for i in 1 2 3 4; do (
  [ -n "${IMAGE:-}" ] && { [ $i = 1 ] || exit 0; cp "$IMAGE" "$work/1"; }
  cp "$work/$i" "$work/$i.first"
  DISK=$work/$i ARCHIVE=$work/root.cpio CPUS=2 MEM=512M timeout $((seconds + 25)) tools/run.sh init=/fuzzdisk -- "$seconds" "$seed" "$first" < /dev/null > "$work/log$i" 2>&1; got=$?
  last=$(grep -a '^round' "$work/log$i" | tail -1 | tr -d '\r')
  if [ $got = 33 ] && ! grep -aq 'not given back\|FAILED' "$work/log$i"; then echo "ok   disk $i: $(grep -a '^rounds' "$work/log$i" | tr -d '\r')"
  else echo "FAIL disk $i: exit $got, seed $seed, at $last"; grep -avE '^round| to 0x|ext4:|^$' "$work/log$i" | tail -"${LINES_SHOWN:-22}"; cp "$work/$i.first" "/tmp/fuzzdisk-$seed-$i.img"; echo "the disk before any damage: /tmp/fuzzdisk-$seed-$i.img"; fi ) > "$work/out$i" & done; wait
cat "$work"/out?
! grep -q FAIL "$work"/out?
