#!/bin/sh
# Builds out/BOOTX64.EFI, the boot program for PCs, and out/stick.img, an image to write to a USB stick: one FAT32
# partition with the boot program, the kernel, its options and its first files. Run tools/build.sh first.
#   ARCHIVE=file.cpio   the first files (default: none)
#   OPTIONS='...'       the kernel's options (default: look at the machine, check it, and save a report on the stick)
#   MICROCODE=file      an update for the processor, as Intel publishes them. Never part of bernel
#   IMAGE=file          where to write the image (default: out/stick.img)
#
# The boot program comes from the same LLVM bitcode as the kernel, compiled for UEFI's target instead.
# Needs the tools of build.sh, lld-link, sgdisk and mtools.
set -eu
cd "$(dirname "$0")/.."
for t in lld-link opt llc llvm-link sgdisk mformat mcopy mmd; do
  command -v $t > /dev/null || { echo "error: $t is not installed"; exit 1; }
done
[ -r out/linked.ll ] || { echo 'error: run tools/build.sh first'; exit 1; }

if [ ! -e out/BOOTX64.EFI ] || [ out/linked.ll -nt out/BOOTX64.EFI ] || [ metal/loader.ll -nt out/BOOTX64.EFI ]; then
  # UEFI's calling rules want a check for each 4 KiB of stack, from a function only Windows has. Ours is small.
  # The names of functions aren't in there since Blood 0.0.29, see build.sh. This program doesn't read them, so they stay empty.
  sed -e 's/^\(@\.fn_[0-9a-f]*\) = external hidden constant i8/\1 = internal constant i8 0/' \
    -e 's/^target datalayout = .*/target datalayout = "e-m:w-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"/' \
    -e 's/^target triple = .*/target triple = "x86_64-unknown-windows"/' \
    -e 's/"probe-stack"="inline-asm" "stack-probe-size"="4096"/"no-stack-arg-probe"/' out/linked.ll > out/loader-in.ll
  llvm-link out/loader-in.ll metal/loader.ll -S -o out/loader-linked.ll
  keep=bn_loader,bn_loader_trap,memcpy,memmove,memset
  for t in bounds bounds_check integer_overflow overflow_among division_by_zero shift_out_of_bounds; do keep=$keep,__blood_trap_$t; done
  opt -passes='internalize,default<Os>' -internalize-public-api-list=$keep out/loader-linked.ll -S -o out/loader.ll
  llc -O2 -mattr=-mmx,-sse,-sse2,-x87,+soft-float -function-sections -filetype=obj out/loader.ll -o out/loader.obj
  lld-link /nologo /subsystem:efi_application /entry:bn_loader /nodefaultlib /opt:ref /out:out/BOOTX64.EFI out/loader.obj
fi

mib=${STICK_MIB:-64}
to=${IMAGE:-out/stick.img}
img=$to.new
trap 'rm -f "$img" "$img.options" "$img.report"' EXIT
rm -f $img
truncate -s ${mib}M $img
# One partition of the type the firmware looks for, from 1 MiB to the end.
sgdisk -Z $img > /dev/null 2>&1 || true
sgdisk -o -n 1:2048:0 -t 1:ef00 -c 1:bernel $img > /dev/null
part="$img@@1M"
mformat -i "$part" -F -v BERNEL -T $((mib * 2048 - 2048 - 34)) -h 64 -s 32 ::
mmd -i "$part" ::/EFI ::/EFI/BOOT ::/bernel
default=look
[ -z "${ARCHIVE:-}" ] || default='look init=/bin/sh -- /script.sh a b'
printf '%s\n' '# Options for bernel, on one line.' "${OPTIONS-$default}" > $img.options
# The one file the kernel may write. Its number says which stick it started from.
printf 'bernel report %s\n%131040s\n' "$(od -An -N8 -tx8 /dev/urandom | tr -d ' ')" '' > $img.report
mcopy -i "$part" out/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$part" out/bernel ::/bernel/kernel
mcopy -i "$part" $img.options ::/bernel/options
mcopy -i "$part" $img.report ::/bernel/report.txt
[ -z "${ARCHIVE:-}" ] || mcopy -i "$part" "$ARCHIVE" ::/bernel/files
[ -z "${MICROCODE:-}" ] || mcopy -i "$part" "$MICROCODE" ::/bernel/microcode
mv $img "$to"
ls -l out/BOOTX64.EFI "$to"
