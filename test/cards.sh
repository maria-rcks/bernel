#!/bin/bash
# Network cards: asks QEMU's network 2000 questions through each driver and checks every answer. Then programs use each card: two
# machines on one cable, an address by DHCP, and a cable that is pulled out. That needs out/vmlinuz and a static busybox. Of Realtek's, QEMU only has the
# old 8139C+. Run tools/build.sh and tools/archive.sh first.
cd "$(dirname "$0")/.."
d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
# name, how many cards, devices
one() {
  ARCHIVE=out/programs.cpio QEMU_MORE="$3" CPUS=${CPUS:-2} MEM=512M timeout 50 tools/run.sh settle init=/hello test=card ${MORE:-} > "$d/$1" 2>&1 < /dev/null
  if [ $? = 33 ] && [ "$(grep -ac 'answered 2000, wrong 0' "$d/$1")" = "$2" ]; then echo "ok   $1"; else echo "FAIL $1"; touch "$d/failed"; grep -a 'card\|panic' "$d/$1"; fi
}
card() { echo "-netdev user,id=$1 -device $2,netdev=$1"; }
one e1000e 1 "$(card a e1000e)" &
one igb 1 "$(card a igb)" &
one rtl8139 1 "$(card a rtl8139)" &
one three 3 "$(card a e1000e) $(card b igb) $(card c rtl8139)" &
# As a firmware may leave it: the card asleep, and the bridge in front of it closed.
MORE=pci=asleep one asleep 1 "-device pcie-root-port,id=bridge,chassis=1 $(card a e1000e,bus=bridge)" &
MORE=defend=all one apart 1 "$(card a e1000e)" &
wait
for c in e1000e igb rtl8139; do ACCEL=tcg one $c-emulated 1 "$(card a $c)" & done
CPUS=1 one one-processor 1 "$(card a e1000e)" &
wait
[ -r out/vmlinuz ] || { echo "FAIL programs: no out/vmlinuz"; exit 1; }
CARD=e1000e sh test/wire.sh narrow || touch "$d/failed"
sh test/wire.sh forged || touch "$d/failed"
sh test/wire.sh hole || touch "$d/failed"
# A card that stops sending after a while is started anew, and nothing but time is lost.
for c in e1000e igb rtl8139; do CARD=$c sh test/wire.sh card=stuck || touch "$d/failed"; done
for c in e1000e igb rtl8139; do for t in "wire.sh" "dhcp.sh" "wire.sh pulled"; do CARD=$c sh test/$t || touch "$d/failed"; done; done
[ ! -e "$d/failed" ]
