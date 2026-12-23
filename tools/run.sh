#!/bin/sh
# Boots out/bernel. CPUS and MEM size the machine, ACCEL=tcg turns KVM off, CPU_FLAGS (",-x2apic") changes the processor; ARCHIVE is a cpio file with
# programs; PLAIN=1 leaves out the device that ends QEMU with a status, so a restart ends it with 0. Arguments go on the
# kernel command line.
cd "$(dirname "$0")/.."
accel=${ACCEL:-kvm}
[ "$accel" = kvm ] && cpu=host || cpu=max
EXITS='-device isa-debug-exit,iobase=0xf4,iosize=0x04'; [ -z "${PLAIN:-}" ] || EXITS=
exec qemu-system-x86_64 -nodefaults -no-user-config -no-reboot -display none -serial stdio \
  -machine q35 -accel "$accel" -cpu "$cpu$CPU_FLAGS" -smp "${CPUS:-4}" -m "${MEM:-1G}" \
  ${EXITS} -kernel out/bernel ${ARCHIVE:+-initrd "$ARCHIVE"} \
  ${DISK:+-drive "file=$DISK,if=none,id=disk,format=raw,cache=${CACHE:-writeback}" -device virtio-blk-pci,drive=disk} ${QEMU_MORE:-} -append "$*"
