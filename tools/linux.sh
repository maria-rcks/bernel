#!/bin/sh
# Boots Linux in the same machine as tools/run.sh, to compare with. LINUX is a kernel image; the program is the first
# argument, further ones go on the kernel command line.
cd "$(dirname "$0")/.."
name=$1; shift
exec qemu-system-x86_64 -nodefaults -no-user-config -no-reboot -display none -serial stdio \
  -machine q35 -accel kvm -cpu "host$CPU_FLAGS" -smp "${CPUS:-4}" -m "${MEM:-1G}" \
  -kernel "${LINUX:-out/vmlinuz}" ${NO_ARCHIVE:--initrd "${ARCHIVE:-out/programs.cpio}"} \
  ${DISK:+-drive "file=$DISK,if=none,id=disk,format=raw,cache=${CACHE:-writeback}" -device virtio-blk-pci,drive=disk} ${QEMU_MORE:-} -append "console=ttyS0 quiet loglevel=0 panic=-1 rdinit=/$name $*"
