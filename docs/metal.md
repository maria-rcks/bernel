# Real machines

How bernel starts on a PC, and what it was written from.

## From the stick to the kernel

`tools/stick.sh` makes `out/stick.img`: one FAT32 partition with `\EFI\BOOT\BOOTX64.EFI`, and in `\bernel` the `kernel`, its `options` as text and its first `files`. The firmware starts the first of these by itself. Secure Boot must be off.

The boot program is `metal/loader.blood`, in the same Blood package as the kernel and built from the same bitcode for UEFI's target. It

1. reads the three files with the firmware's own file functions,
2. puts the kernel at 2 MiB if that is free, or else anywhere on a 2 MiB boundary below 4 GiB,
3. notes the picture memory, the ACPI and SMBIOS tables, and a page below 1 MiB for the other processors,
4. builds the first page tables, takes the memory map and ends the firmware's services,
5. enters `metal_start` in `arch/boot.S` with the same start information a PVH loader would give, and a block of its own beside it.

It writes nothing to any disk. When something is missing it says what, waits half a minute and gives the machine back.

    ARCHIVE=out/programs.cpio OPTIONS='init=/hello stay' tools/stick.sh
    tools/pc.sh

`tools/pc.sh` starts the image in QEMU with OVMF, from a USB, NVMe, AHCI or virtio disk (`STICK=`).

## Keyboards

One thread, `usb_run`, starts every xHCI controller, finds devices as they come and go, also behind hubs, and listens to keyboards through the simple report that all of them know. It also looks at the old PS/2 controller. For now it asks a few hundred times a second instead of using interrupts. Keys become the bytes a terminal of type `linux` sends, and an interrupt on the first processor hands them to the console. The layout is American.

## What isn't Blood, and why

| What | Why |
|---|---|
| `metal_start` in `arch/boot.S`, 25 lines | loads the segment registers and a stack before any compiled code can run |
| `efi` and `kernel_enter` in `tools/gen-hw.sh` | UEFI passes arguments its own way, and Blood can't jump to an address with chosen registers |
| `metal/loader.ll` | the copy functions LLVM calls by itself, a page of variables, and what a failed check calls. In the kernel `arch/boot.S` has these |

## Sources

No source of Linux or other copyleft code was opened.

Opened while writing:

| For | What |
|---|---|
| USB controllers | Intel's *eXtensible Host Controller Interface for USB*, revision 1.2; FreeBSD's `sys/dev/usb/controller/xhcireg.h` and the defines of `xhci.h` (BSD-2-Clause, Hans Petter Selasky), for the numbers of bits. No code was taken |

Written from general knowledge of the published documents, without them at hand, and checked against OVMF and QEMU: USB 2.0 and HID 1.11 (descriptors, hubs, the keyboard report), the key numbers of the HID usage tables, the PS/2 controller and its key numbers, UEFI (system table, boot services, file, graphics output and memory map), the PE and ELF formats, the memory type table of Intel's manual, and the VT100 and ECMA-48 escape sequences. The letters were drawn for bernel.
