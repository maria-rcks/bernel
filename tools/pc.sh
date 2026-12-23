#!/bin/sh
# Boots out/stick.img as a PC would: UEFI firmware (OVMF), the stick on a USB port, a screen and a USB keyboard.
# CPUS, MEM, ACCEL and CPU_FLAGS as in run.sh. STICK=nvme, ahci or virtio puts the image elsewhere, KEYBOARD=hub puts the
# keyboard behind a hub and KEYBOARD=ps2 makes it an old one, QEMU_MORE adds devices,
# EXIT= leaves out the device that ends QEMU with the kernel's status, as on a real machine,
# DISPLAY_AS='-display gtk' shows the screen (default: none). The image itself is only written with SNAPSHOT=off.
cd "$(dirname "$0")/.."
accel=${ACCEL:-kvm}
[ "$accel" = kvm ] && cpu=host || cpu=max
code=${OVMF_CODE:-/usr/share/OVMF/OVMF_CODE_4M.fd}
vars=$(mktemp); trap 'rm -f "$vars"' EXIT
cp "${OVMF_VARS:-/usr/share/OVMF/OVMF_VARS_4M.fd}" "$vars"
case ${STICK:-usb} in
usb) stick='-device usb-storage,bus=usb.0,drive=stick,bootindex=1' ;;
nvme) stick='-device nvme,serial=stick,drive=stick,bootindex=1' ;;
ahci) stick='-device ide-hd,bus=ide.0,drive=stick,bootindex=1' ;;
virtio) stick='-device virtio-blk-pci,drive=stick,bootindex=1' ;;
esac
case ${KEYBOARD:-usb} in
usb) keyboard='-device usb-kbd,bus=usb.0' ;;
hub) keyboard='-device usb-hub,bus=usb.0,port=2 -device usb-kbd,bus=usb.0,port=2.3' ;;
ps2) keyboard= ;;
esac
qemu-system-x86_64 -nodefaults -no-user-config -no-reboot ${DISPLAY_AS:--display none} -serial "${SERIAL:-stdio}" \
  -machine q35 -accel "$accel" -cpu "$cpu$CPU_FLAGS" -smp "${CPUS:-4}" -m "${MEM:-2G}" \
  -drive "if=pflash,format=raw,readonly=on,file=$code" -drive "if=pflash,format=raw,file=$vars" \
  -device "${VIDEO:-VGA}" -device qemu-xhci,id=usb $keyboard \
  -drive "if=none,id=stick,format=raw,file=${IMAGE:-out/stick.img},snapshot=${SNAPSHOT:-on}" $stick \
  ${EXIT--device isa-debug-exit,iobase=0xf4,iosize=0x04} ${QEMU_MORE:-} "$@"
