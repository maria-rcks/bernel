# Real machines

How bernel starts on a PC, and what it was written from.

Not tried on a real machine yet. Everything here was checked in QEMU with OVMF only:

| Command | What it does |
|---|---|
| `test/pc.py` | starts the stick on 38 virtual PCs: types on them, also the moment the prompt appears and while the stick is set up, holds a key, pulls a keyboard out with keys down, looks at the signs on the screen, plugs keyboards and hubs in and out, restarts and switches off, and checks that the stick writes nothing but its report |
| `test/disks.sh` | NVMe and SATA under the ext4 stress test, a disk that runs full from several sides, files that are saved and named at the same moment, disks that fail, answer late or never, and that a disk nobody named isn't written |
| `test/cards.sh` | each network card QEMU has: 2000 questions through its driver, and then programs on two machines that talk over it, get an address by DHCP, and go on after the cable was pulled out |
| `test/apart.py` | what a program's page tables show of the kernel, seen from outside, and NMIs between the two tables |

## Trying a machine

    tools/build.sh && tools/archive.sh
    ARCHIVE=out/programs.cpio tools/stick.sh
    sudo dd if=out/stick.img of=/dev/sdX bs=4M conv=fsync     # sdX is the stick. Everything on it is lost

**Make the stick from a version after `8ec3366`.** Up to that one the kernel ignores the programs on a stick, without a word, when the machine has more than about 1 GB of memory.

Switch Secure Boot off in the machine's setup, plug the stick and a keyboard into USB ports, and choose the stick in the boot menu (often F12). In about 15 seconds the screen says what the machine is, what works, and what has no driver, and ends with **DONE**. A photo of that screen is enough to go on with. The full report is on the stick, in `bernel/report.txt`.

**It writes to no disk of the machine.** Disks are only read. On the stick itself it writes to one file, which `tools/stick.sh` made for it: the kernel looks for a stick whose `report.txt` has the number the boot program read, and refuses to write any sector outside that file. Serial numbers of the machine are not read; those of its disks are in the report.

### The open points, in about ten minutes

QEMU can't show these. It takes a PC with a network cable in, a stick and a keyboard. Nothing is written to its disks.

1. **The stick as above.** Note down or take a photo of:
   - each disk of the PC with a speed behind it. One that is missing may have been asleep or behind a closed bridge. `a device was asleep and is awake now` in the report says that one was
   - each network card with the speed of its cable, and more than 0 packets heard
   - whether typing works at the end, also after the keyboard was moved to another port
2. **The same stick with a shell.** Make it with `ARCHIVE=out/programs.cpio OPTIONS='init=/bin/busybox -- setsid -c /bin/busybox sh' tools/stick.sh`, write it as above and start from it. This one does send into the network. Type:
   - `busybox ip link set eth0 up`, wait five seconds, `busybox ip link show eth0`: it says `LOWER_UP`
   - `busybox udhcpc -i eth0 -n -q -s /bin/true`: it says `lease of`, an address, `obtained`, and which server gave it
   - `busybox ip addr add ADDRESS/24 dev eth0` with that address, then `busybox ping -c 20 SERVER`: 20 answers, none missing
   - pull the cable out and look again with `busybox ip link show eth0`: `LOWER_UP` is gone. Put it back, and after five seconds it is there and `ping` works
   - `busybox ping -s 1400 -c 200 -i 0.01 SERVER`: with a Realtek card this is where packets that wait to be sent would show, as answers that come late or not at all
3. **Send** the photos, `bernel/report.txt` from the stick, and what the PC is.

What ten minutes can't show: a disk that hangs or has bad sectors, and SATA or USB controllers that only know 32 bits of an address. Who has such a PC can do step 1 on it, and the first lines on the screen say what became of them.

If it doesn't get that far:

| What the screen shows | What it means |
|---|---|
| the machine's own menu again, or a message about security | the firmware didn't start the stick |
| `the first files are NOT used` and a reason | the stick has programs, and the kernel couldn't take them from the boot program. Please send a photo of it |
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

**The first program waits until the keyboards work.** A keyboard forgets what is typed before it is set up, and nobody can ask it for that later. So whatever was plugged in at the start is set up first, for at most 3 seconds. Ports get 100 ms to settle, once for all of them. USB sticks and everything faster than USB 2 come after the keyboards, so a slow or broken stick holds nobody up. A keyboard that is plugged in later works about as soon as it did before.

What that costs, from the kernel's start to the first program, the middle of 5 starts in QEMU on a busy host:

| Machine | Before | Now |
|---|---|---|
| no USB | 29 ms | 32 ms |
| USB, no keyboard | 29 ms | 142 ms |
| a keyboard | 27 ms | 169 ms |
| a keyboard behind a hub | 79 ms | 331 ms |
| a keyboard and a stick | 39 ms | 175 ms |
| a keyboard and a stick that never answers | 254 ms | 252 ms |

Keys typed at once were lost in every one of the starts with a keyboard before, and in none now. Real controllers and keyboards may take longer than QEMU's; that hasn't been measured.

**Nothing keeps the thread from listening.** Every wait in it, for a port, a stick or a hub, goes on collecting reports. 64 are asked for at once, so the controller stores more than a second of typing by itself while the thread or its processor stands still. With 8, and a thread that only slept while a port settled, a pause of 0.8 seconds on a crowded host lost keys and left others down.

**No key stays down for ever.** After an error, after a time when no report was asked for, and every second while something is held, the keyboard is asked what is down (`GET_REPORT`), and the rest is let go. One that is unplugged lets go of everything. A key only repeats while the thread has looked at least every 100 ms, because after a pause its end may still be on the way. It repeats for as long as the keyboard says it is down. Only when that can't be trusted it ends after 30 seconds: when the keyboard doesn't answer, or when reports went uncollected or failed since the key went down, as then a virtual keyboard may have lost the end itself and say for ever that it is down.

## The machine

- **Clock.** The TSC is measured against ACPI's timer, which every PC has, and without one against the old timer chip, until two tries agree. Both say how much time really passed, so a pause meanwhile does no harm. Where the processor states its own rate and both agree, that is used. Firmware that starts the processors' clocks at different times is corrected.
- **Restart and off.** ACPI's reset register, then the chipset's, then the keyboard controller's. Off needs two numbers from the firmware's own program, which is searched for them and not run.
- **What was printed is kept** in 64 KiB of memory at a fixed place, past the caches. After a restart without a power cut the boot program finds it, and the kernel says how the last run ended, and after a panic also why.
- **Errors of the hardware** stop the kernel with the processor's own report, instead of switching the machine off.

## Disks

NVMe, with a queue for each processor as far as the disk has enough, and SATA through AHCI, with up to eight commands waiting. Both become ordinary disks, `/dev/vda` and on, with their partitions as `/dev/vda1` and on.

**They are only read.** Writing needs `write=SERIAL` among the kernel's options, with the serial number the kernel prints at start. The drivers check this themselves before every command.

The root can be on one: `root=/dev/vda1 rw write=SERIAL`. Names go by the order in which disks are found, so they may differ on another machine. `root=PARTUUID=` with the partition's id finds it wherever it is.

A disk that reports an error passes it on. One that leaves a command without an answer for 20 seconds (SATA: 30) is stopped first, so it can't write to memory any more, then started anew, and everything it had is sent once more. Only a command that stays without an answer the second time too has failed, and the disk goes on. After three of those in a row, or when it never answered anything, it is switched off. An NVMe disk that says itself that it broke down is started anew as soon as a command waits for more than a second. A finished command whose interrupt got lost is found within a second.

Not used yet: disks with sectors of other sizes than 512 bytes or, on NVMe, 4 KiB; SATA in the old IDE mode, and SATA controllers that only know 32 bits of an address, when the machine has memory past 4 GiB: they would write where somebody else's bytes are. `sata=32` among the options treats every controller as one of those, to try that in QEMU; drives behind RAID or Intel's VMD.

## Network cards

| Cards | Where from | Tried with |
|---|---|---|
| Intel's in chipsets: 82579, I217 to I219 up to the 13th generation; and the 82574 | Intel's own driver for FreeBSD, with all it does around these cards' faults that concerns one pair of rings | the 82574 in QEMU; the chipsets' way forced on it |
| Intel's 82576, I210, I211, I350, I225, I226 | the same | the 82576 in QEMU |
| Realtek's RTL8168 and RTL8111, revisions B to H | Realtek's data sheet for revision B; for the later ones, which have none, FreeBSD's driver | the RTL8139C+ in QEMU, an older card with the same rings |

Each becomes a link, `eth0` and on, and programs use it like a virtio card. It is down until a program switches it on, and sends nothing before. Whether the cable carries something shows as `RUNNING`. All of that is tried in QEMU only, with the e1000e, the 82576 and the old Realtek. Only a real machine can show how the other cards behave, above all how they find their speed and how they take a cable that comes and goes. A card that has something to send and doesn't get on for five seconds is started anew. `card=stuck` among the options makes each card stop after 200 packets, to try that. The stick only listens for three seconds and **sends nothing**, so it can be tried in any network.

Not there: Realtek's RTL8125 and its relatives, because the maker publishes no data sheet and QEMU has none; Intel's chipsets of 2023 and later; the small programs some Realtek cards want for their cable side; and waking a card that the firmware put to deep sleep, which can happen to an I218 or I219 without a cable.

## Processor bugs and microcode

`metal/defend.blood` decides at boot what this processor needs. `defend=all` forces everything, and `defend=none` leaves out all but the separate page tables, which only `meltdown=allow` does. The stick's screen says what is on and what is missing.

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

An update of the processor's microcode is applied before the kernel asks what the processor can do, if the stick has one: `MICROCODE=file tools/stick.sh`, with a file as Intel publishes them. bernel doesn't contain any. Two threads of one core must not load at the same time, so all processors take turns, and the second on a core finds it done. The choice of the right update is tested with Intel's files; loading one is not, because a virtual machine can't. AMD's format isn't read yet.

`panic=60` restarts a machine a minute after a panic, for one that nobody watches, however it was started.

## What only real machines do

- **USB ports on the wrong controller.** Intel's chipsets of 2012 to 2014 give their ports to an older controller first. Each port that may be moved is moved, and no other bit is touched. Read twice against the data sheets of the 7 and the mobile 8 series, never run.
- **USB controllers of 32 bits.** One that only knows 32 bits of an address would write where somebody else's bytes are when a machine has memory past 4 GiB. Everything for USB comes from memory below that then, kept for it at the start, so its keyboards work. `usb=32` treats every controller as one of those.
- **Devices asleep, and bridges closed.** Firmware may leave a device in its deep sleep, and may take away a bridge's right to pass on what devices behind it read and write. Then a disk or a card answers a little or not at all. Every bridge on the way is opened, and each device that has a driver is woken. Tried in QEMU with `pci=asleep`, which makes it so first. QEMU doesn't mind when a bridge may not pass on reads and writes of memory by devices, so that half only shows on a real machine.
- **Memory closed to devices.** Some firmware leaves the protection of memory from devices, and the redirection of their interrupts, switched on. Tried with a kernel that switches both on by itself first: without the way out, disk and network are dead, with it both work. A third mechanism, protected ranges, is in the code as the specification has it, but QEMU doesn't have it.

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
| NVMe | *NVM Express Base Specification* 2.0c; FreeBSD's `sys/dev/nvme/nvme.h` (BSD-2-Clause, Intel) for numbers, and its `nvme_ctrlr.c` and `nvme_qpair.c` (the same) for what it does when a disk stops answering |
| SATA | the register names and numbers in FreeBSD's `sys/dev/ahci/ahci.h` (BSD-2-Clause, Alexander Motin and Søren Schmidt); its `ahci.c` (the same) for controllers that know 32 bits of an address, and for commands that time out |
| Intel's network cards | FreeBSD's `sys/dev/e1000` and `sys/dev/igc` (BSD-3-Clause, Intel; `if_em.c`, `if_igc.c` and `igc_txrx.c` BSD-2-Clause): headers, resets, rings, link and corrections. No code was taken over, but the order of steps and the numbers are theirs |
| Realtek's | *RTL8111B/RTL8168B Registers Datasheet* 1.0; FreeBSD's `sys/dev/re/if_re.c` (BSD-4-Clause, Bill Paul) and `sys/dev/rl/if_rlreg.h` (BSD), for the revisions after B, and for cards that have to be told again to send |
| PCI | FreeBSD's `sys/dev/pci/pci.c`, `pci_pci.c` and `pcireg.h` (BSD-2-Clause), for how long a device takes to wake and what it forgets |
| Chipsets | Intel's *7 Series / C216 Chipset Family PCH Datasheet* 326776-003, 17.1.33 to 17.1.36, and the *Mobile 4th Generation Core I/O Datasheet*, 13.1.33 to 13.1.36 |
| Devices and memory | Intel's *Virtualization Technology for Directed I/O* 2.2 (D51397-006), 8.3, 10.4.4, 10.4.5 and 10.4.16 |
| Microcode | two pages of Intel's manual, volume 3, 9.11.3 to 9.11.6; FreeBSD's `sys/x86/x86/ucode.c` and `ucode.h` (BSD-2-Clause) |
| Defenses | the names and bits in FreeBSD's `sys/x86/include/specialreg.h` (BSD-3-Clause); Intel's published microcode files, as data to test with |
| ACPI | the layout of the FADT in `actbl.h` of Intel's ACPICA, as FreeBSD has it |

Written from general knowledge of the published documents, without them at hand, and checked against OVMF and QEMU: USB 2.0 and HID 1.11 (descriptors, hubs, the keyboard report), the key numbers of the HID usage tables, the PS/2 controller and its key numbers, ACPI's sleep and reset, Intel's registers for machine checks and the TSC, message interrupts of PCI, the working of AHCI and the ATA commands, USB storage and its SCSI commands, GPT and FAT32, SMBIOS, the processors' sensors, Intel's and AMD's guidance on speculative execution, UEFI (system table, boot services, file, graphics output and memory map), the PE and ELF formats, the memory type table of Intel's manual, and the VT100 and ECMA-48 escape sequences. The letters and signs were drawn for bernel.
