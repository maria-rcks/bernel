# Real machines

How bernel starts on a PC, and what it was written from.

Not tried on a real machine yet. Everything here was checked in QEMU with OVMF only.

## Trying a machine

    tools/build.sh && tools/archive.sh
    ARCHIVE=out/programs.cpio tools/stick.sh
    sudo dd if=out/stick.img of=/dev/sdX bs=4M conv=fsync     # sdX is the stick. Everything on it is lost

Switch Secure Boot off in the machine's setup, plug the stick and a keyboard into USB ports, and choose the stick in the boot menu (often F12). In about 15 seconds the screen says what the machine is, what works, and what has no driver, and ends with **DONE**. A photo of that screen is enough to go on with. The full report is on the stick, in `bernel/report.txt`.

**It writes to no disk of the machine.** Disks are only read. On the stick itself it writes to one file, which `tools/stick.sh` made for it: the kernel looks for a stick whose `report.txt` has the number the boot program read, and refuses to write any sector outside that file. Serial numbers of the machine are not read; those of its disks are in the report.

If it doesn't get that far:

| What the screen shows | What it means |
|---|---|
| the machine's own menu again, or a message about security | the firmware didn't start the stick |
| `can't start:` and a reason | the boot program gave up; it goes back to the firmware after half a minute |
| `starting it` and nothing more | the kernel died before its first line |
| lines, and then `panic` | a photo of it says why. After Ctrl+Alt+Del or the reset button, not the power switch, the next start repeats it and puts it in the report |

## From the stick to the kernel

`tools/stick.sh` makes `out/stick.img`: one FAT32 partition with `\EFI\BOOT\BOOTX64.EFI`, and in `\bernel` the `kernel`, its `options` as text, its first `files` and room for the report. Without options of your own it looks at the machine, as above (`look`). The firmware starts the first of these by itself. Secure Boot must be off.

The boot program is `metal/loader.blood`, in the same Blood package as the kernel and built from the same bitcode for UEFI's target. It

1. reads the files with the firmware's own file functions,
2. puts the kernel at 2 MiB if that is free, or else anywhere on a 2 MiB boundary below 4 GiB,
3. notes the picture memory, the ACPI and SMBIOS tables, and a page below 1 MiB for the other processors,
4. builds the first page tables, takes the memory map and ends the firmware's services,
5. enters `metal_start` in `arch/boot.S` with the same start information a PVH loader would give, and a block of its own beside it.

It writes nothing to any disk. When something is missing it says what, waits half a minute and gives the machine back.

    ARCHIVE=out/programs.cpio OPTIONS='init=/hello stay' tools/stick.sh
    tools/pc.sh

`tools/pc.sh` starts the image in QEMU with OVMF, from a USB, NVMe, AHCI or virtio disk (`STICK=`).

## Keyboards

One thread, `usb_run`, starts every xHCI controller, finds devices as they come and go, also behind hubs, and listens to keyboards through the simple report that all of them know. A controller's message interrupt wakes it. The old PS/2 controller has none here, so with one of those the thread looks 300 times a second. Keys become the bytes a terminal of type `linux` sends, and an interrupt on the first processor hands them to the console. The layout is American.

## The machine

- **Clock.** The TSC is measured against ACPI's timer, which every PC has, and without one against the old timer chip. Where the processor states its own rate and both agree, that is used. Firmware that starts the processors' clocks at different times is corrected.
- **Restart and off.** ACPI's reset register, then the chipset's, then the keyboard controller's. Off needs two numbers from the firmware's own program, which is searched for them and not run.
- **What was printed is kept** in 64 KiB of memory at a fixed place, past the caches. After a restart without a power cut the boot program finds it, and the kernel says how the last run ended, and after a panic also why.
- **Errors of the hardware** stop the kernel with the processor's own report, instead of switching the machine off.

## Disks

NVMe, with a queue for each processor as far as the disk has enough, and SATA through AHCI, with up to eight commands waiting. Both become ordinary disks, `/dev/vda` and on.

**They are only read.** Writing needs `write=SERIAL` among the kernel's options, with the serial number the kernel prints at start. The drivers check this themselves before every command.

The root can be on one: `root=/dev/vda rw write=SERIAL`. Names go by the order in which disks are found, so they may differ on another machine.

A disk that reports an error passes it on. One that doesn't answer for 20 seconds (SATA: 30) is switched off first, so it can't write to memory any more, and then its requests fail. A finished command whose interrupt got lost is found within a second.

Not used yet: disks with sectors of other sizes than 512 bytes or, on NVMe, 4 KiB; SATA in the old IDE mode; drives behind RAID or Intel's VMD.

## Network cards

Intel's: those in chipsets (82579, I217 to I219) and the 82574, and the newer sort (82576, I210, I211, I350, I225, I226). `metal/card.blood` drives both with one pair of rings each. There is no network stack yet to use them. `test=card` asks QEMU's network 2000 questions and checks the answers. Only the 82574 and the 82576 could be tried, because QEMU has no others.

The stick only listens for three seconds and **sends nothing**, so it can be tried in any network.

Not there yet: Realtek's cards. QEMU has none of the kind that PCs have.

## Processor bugs and microcode

`metal/defend.blood` decides at boot what this processor needs. `defend=all` forces everything, and `defend=none` leaves out all but the separate page tables, which only `meltdown=allow` does.

**Meltdown.** Affected are processors that aren't AMD's or Hygon's and don't say they are free of it, which means Intel's up to about 2018. What the separate tables cost there isn't known yet. Forced on an EPYC without the bug, in a nested virtual machine, middle of nine boots in turns, in nanoseconds:

| | shared tables | separate |
|---|---|---|
| `getppid` | 36 (35 to 38) | 481 (461 to 505) |
| page fault, 4 KiB | 318 (296 to 464) | 772 (755 to 866) |
| one byte through a pipe, in and out | 216 (211 to 230) | 1290 (1266 to 1316) |
| a signal to itself | 743 (704 to 817) | 2628 (2567 to 2728) |
| thread, start and join | 16078 (15088 to 18100) | 23105 (19987 to 25915) |
| `fork`, exit, wait | 27959 (17347 to 32799) | 32278 (26551 to 33120) |

The left column is the same as before the change, within its range, in all 15 rows of the test. Seen from outside, through QEMU's monitor, a running program's tables reached the kernel's memory in 40 of 40 looks with shared tables and in none with separate ones.
 The stick's screen says what is on and what is missing.

An update of the processor's microcode is applied before the kernel asks what the processor can do, if the stick has one: `MICROCODE=file tools/stick.sh`, with a file as Intel publishes them. bernel doesn't contain any. The choice of the right update was checked with Intel's files; loading one was not, because a virtual machine can't. AMD's format isn't read yet.

`panic=60` restarts a machine a minute after a panic, for one that nobody watches.

Two things that real machines do and QEMU doesn't are handled without having been seen: Intel's chipsets of 2012 to 2014 give their USB ports to an older controller first, and some firmware leaves the protection of memory from devices switched on.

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
| NVMe | *NVM Express Base Specification* 2.0c; FreeBSD's `sys/dev/nvme/nvme.h` (BSD-2-Clause, Intel) for numbers |
| SATA | the register names and numbers in FreeBSD's `sys/dev/ahci/ahci.h` (BSD-2-Clause, Alexander Motin and Søren Schmidt) |
| Network cards | the register numbers in FreeBSD's `sys/dev/e1000` and `sys/dev/igc` headers (BSD-3-Clause, Intel) |
| Defenses | the names and bits in FreeBSD's `sys/x86/include/specialreg.h` (BSD-3-Clause); Intel's published microcode files, as data to test with |
| ACPI | the layout of the FADT in `actbl.h` of Intel's ACPICA, as FreeBSD has it |

Written from general knowledge of the published documents, without them at hand, and checked against OVMF and QEMU: USB 2.0 and HID 1.11 (descriptors, hubs, the keyboard report), the key numbers of the HID usage tables, the PS/2 controller and its key numbers, ACPI's sleep and reset, Intel's registers for machine checks and the TSC, message interrupts of PCI, the working of AHCI and the ATA commands, USB storage and its SCSI commands, GPT and FAT32, SMBIOS, the processors' sensors, Intel's DMA remapping, the format of microcode files, Intel's and AMD's guidance on speculative execution, UEFI (system table, boot services, file, graphics output and memory map), the PE and ELF formats, the memory type table of Intel's manual, and the VT100 and ECMA-48 escape sequences. The letters were drawn for bernel.
