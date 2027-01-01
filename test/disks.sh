#!/bin/bash
# Real disks, as QEMU plays them: NVMe and SATA under the stress test with ext4, disks that fail, answer late or never, and
# that a disk nobody named is never written. Run tools/build.sh and tools/archive.sh first. Needs e2fsprogs and a static
# busybox. About two minutes.
cd "$(dirname "$0")/.."
d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
# SeaBIOS takes the last page of what QEMU loaded when there is an NVMe disk, so the archive gets some room at its end.
cp out/programs.cpio "$d/programs"; truncate -s +256K "$d/programs"
nvme='-device nvme,serial=test-1,drive=d'; sata='-device ide-hd,bus=ide.0,serial=test-1,drive=d'
say() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; touch "$d/failed"; [ -z "$3" ] || tr -d '\r' < "$3" | grep -av ' to 0x' | tail -8 | sed 's/^/     | /'; fi; }

# name, device, "write" or "read", exit status, command line
stress() {
  local img=$d/$1.img log=$d/$1.txt before after fine=0
  truncate -s "${SIZE:-600M}" "$img"; mke2fs -q -t ext4 -b 4096 "$img"; before=$(md5sum < "$img")
  ARCHIVE=$d/programs QEMU_MORE="-drive file=$img,if=none,id=d,format=raw,cache=${CACHE:-writeback} $2" CPUS=${CPUS:-4} MEM=2G timeout ${WITHIN:-55} tools/run.sh $5 > "$log" 2>&1 < /dev/null
  [ $? = "$4" ] || fine=1
  after=$(md5sum < "$img"); e2fsck -fn "$img" > /dev/null 2>&1 || fine=1
  if [ "$3" = read ]; then [ "$before" = "$after" ] && grep -qa 'only read' "$log" || fine=1; else grep -qa 'done, wrong 0' "$log" || fine=1; fi
  [ -z "${SAYS:-}" ] || grep -qa "$SAYS" "$log" || fine=1
  say $fine "$1" "$log"; rm -f "$img"
}
all='init=/disk write=test-1 -- stress 8 16 1'
stress nvme "$nvme" write 33 "$all" &
stress sata "$sata" write 33 "$all" &
stress nvme-unnamed "$nvme" read 35 'init=/disk -- stress 2 4 1' &
stress sata-unnamed "$sata" read 35 'init=/disk -- stress 2 4 1' &
stress nvme-nearly-named "$nvme" read 35 'init=/disk write=test- -- stress 2 4 1' &
wait
# It runs full from several sides, and what was written stays.
SIZE=100M CACHE=unsafe CPUS=8 stress nvme-full "$nvme" write 33 'init=/disk write=test-1 -- full 6 8 1' &
SIZE=60M CACHE=unsafe CPUS=2 stress sata-scraps "$sata" write 33 'init=/disk write=test-1 -- scraps 5' &
SIZE=60M CACHE=unsafe CPUS=2 stress sata-full "$sata" write 33 'init=/disk write=test-1 -- full 6 3 2' &
# One thread saves a file while another names it, and both write its inode.
CACHE=unsafe CPUS=4 stress nvme-together "$nvme" write 33 'init=/disk write=test-1 -- together 10 2 1' &
CACHE=unsafe CPUS=2 stress sata-together "$sata" write 33 'init=/disk write=test-1 -- together 10 1 2' &
wait
few='init=/disk write=test-1 -- stress 5 4 1'
ACCEL=tcg CPUS=2 stress nvme-emulated "$nvme" write 33 "$few" &
ACCEL=tcg CPUS=2 stress sata-emulated "$sata" write 33 "$few" &
CPUS=8 stress nvme-few-queues "$nvme,max_ioqpairs=2,mdts=3" write 33 "$all" &
stress sata-32-bits "$sata" write 33 "sata=32 $all" &
# As a firmware may leave them: the disks asleep, and the bridge in front of one closed.
stress nvme-asleep "-device pcie-root-port,id=bridge,chassis=1 $nvme,bus=bridge" write 33 "pci=asleep $few" &
# A disk that forgets a command while many others run: it is started anew, and nothing gets lost. That takes up to 30 seconds
# more.
SAYS='was started anew' WITHIN=150 stress nvme-forgets "$nvme" write 33 'forgets=300 init=/disk write=test-1 -- stress 26 4 1' &
SAYS='was started anew' WITHIN=150 stress sata-forgets "$sata" write 33 'forgets=300 init=/disk write=test-1 -- stress 36 4 1' &
CPUS=1 stress nvme-one-processor "$nvme" write 33 "$all" &
CPUS=4 stress nvme-apart "$nvme" write 33 "defend=all $all" &
wait

# ---- disks that misbehave: every run must end by itself, without a panic
mkdir -p "$d/r/bin"; cp "$(command -v busybox)" "$d/r/bin/busybox"
cat > "$d/r/t.sh" <<'X'
#!/bin/busybox sh
b=/bin/busybox
$b mkdir -p /dev /w; $b mount -t devtmpfs dev /dev
case $1 in
read) for i in 0 1 2 3; do $b dd if=/dev/vda of=/dev/null bs=64k count=64 skip=$((i * 64)) 2>&1 | $b grep -c error; done ;;
write) $b mount -t ext4 /dev/vda /w && $b dd if=/dev/zero of=/w/f bs=64k count=40 2>/dev/null; $b sync ;;
one) $b dd if=/dev/vda of=/dev/null bs=4k count=1 && echo "an answer" ;;
esac
echo "script done"
X
chmod +x "$d/r/t.sh"; (cd "$d/r" && find . -mindepth 1 | sed 's/^..//' | cpio --quiet -o -H newc) > "$d/bad"; truncate -s +256K "$d/bad"
# name, drive, device, script, text that must appear
bad() {
  local log=$d/$1.txt fine=0
  ARCHIVE=$d/bad QEMU_MORE="$2 $3" CPUS=2 MEM=${MEM:-512M} timeout ${LIMIT:-57} tools/run.sh init=/t.sh write=test-1 ${MORE:-} -- "$4" > "$log" 2>&1 < /dev/null || true
  grep -qa 'script done' "$log" && ! grep -qa panic "$log" && grep -qaE "$5" "$log" || fine=1
  [ -z "${SAYS:-}" ] || grep -qa "$SAYS" "$log" || fine=1
  say $fine "$1" "$log"
}
fails() { # event, image, sector
  printf '[inject-error]\nevent = "%s"\nerrno = "5"\nonce = "off"\n%s' "$1" "${3:+sector = \"$3\"
}" > "$2.conf"; truncate -s 100M "$2"; mke2fs -q -F -t ext4 -b 4096 "$2"
  echo "-drive file.driver=blkdebug,file.config=$2.conf,file.image.driver=file,file.image.filename=$2,format=raw,if=none,id=d,werror=report,rerror=report"
}
takes() { echo "-drive driver=null-co,size=100M,read-zeroes=on,latency-ns=$1,if=none,id=d"; }
# A root that can't be read: the start ends and says why, instead of waiting for ever.
rootless() { # name, drive, device
  ARCHIVE= QEMU_MORE="$2 $3" CPUS=2 MEM=512M timeout 90 tools/run.sh root=/dev/vda init=/x > "$d/$1.txt" 2>&1 < /dev/null
  [ $? = 35 ] && grep -qa 'there is no root file system' "$d/$1.txt"; say $? "$1" "$d/$1.txt"
}
rootless nvme-root-fails "$(fails read_aio "$d/f" 0)" "$nvme" &
rootless sata-root-fails "$(fails read_aio "$d/g" 0)" "$sata" &
# The BIOS waits for this one first, and then the kernel for 30 seconds.
rootless sata-root-silent "$(takes 32000000000)" "$sata" &
# Partitions are looked for before anything else runs.
bad nvme-no-table "$(fails read_aio "$d/h" 0)" "$nvme" read '^1' &
bad sata-no-table "$(fails read_aio "$d/i" 0)" "$sata" read '^1' &
bad nvme-bad-sector "$(fails read_aio "$d/a" 4096)" "$nvme" read '^1' &
bad sata-bad-sector "$(fails read_aio "$d/b" 4096)" "$sata" read '^1' &
bad nvme-no-writes "$(fails write_aio "$d/c")" "$nvme" write 'Input/output error' &
bad sata-no-writes "$(fails write_aio "$d/e")" "$sata" write 'Input/output error' &
bad nvme-slow "$(takes 1500000000)" "$nvme" one 'an answer' &
bad sata-slow "$(takes 1500000000)" "$sata" one 'an answer' &
# A controller that only knows 32 bits of an address, in a machine with more memory than that.
MEM=5G MORE=sata=32 bad sata-32-bits-5G "$(takes 0)" "$sata" one "can't reach memory past 4 GiB" &
MEM=5G bad sata-5G "$(takes 0)" "$sata" one 'an answer' &
# It forgets the same command twice. Then only that one fails, and the disk goes on.
SAYS='twice and has failed' LIMIT=90 MORE='forgets=20 forgets=twice' bad nvme-forgets-twice "$(takes 0)" "$nvme" read '^0' &
SAYS='twice and has failed' LIMIT=120 MORE='forgets=20 forgets=twice' bad sata-forgets-twice "$(takes 0)" "$sata" read '^0' &
# It breaks down on the same command each time. That one fails in the end, and the disk goes on.
SAYS='each time the disk broke down' LIMIT=90 MORE='forgets=20 forgets=breaks' bad nvme-breaks "$(takes 0)" "$nvme" read '^0' &
# It gives up after 20 seconds. QEMU holds the processor until its own time is over, so that can't be much later.
bad nvme-silent "$(takes 26000000000)" "$nvme" one 'is switched off' &
wait
[ ! -e "$d/failed" ]
