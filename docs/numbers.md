# All numbers

bernel against other kernels that run Linux programs. Every kernel runs the same program, and the program checks every answer: a row whose calls didn't do what they should gets no number.

<!-- count -->
Of 18 rows bernel is fastest in 13, level in 5 and behind in 0, always against the best of all others. In 2 of the level ones somebody else has the better middle.
<!-- end -->

*Fastest* and *behind* mean that the ranges of all boots don't touch. Otherwise it is *level*, and the table says who has the better middle.

## Calls

Nanoseconds each, less is better. The middle boot of nine, and the fastest and slowest in brackets. 2 processors, 4 GiB.

<!-- calls -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| getppid | 44 (42 to 49) | 55 (51 to 58) | 53 (50 to 57) | 43 (40 to 46) | 105 (98 to 118) | 652 (618 to 708) | 2,343 (1,354 to 2,483) | 563 (538 to 601) | level, small Linux leads |
| clock_gettime call | 65 (63 to 71) | 90 (83 to 92) | 85 (81 to 91) | 81 (76 to 89) | 141 (134 to 156) | 670 (626 to 709) | 2,456 (1,475 to 2,546) | 761 (675 to 814) | fastest |
| unknown call | 39 (36 to 42) | 52 (48 to 55) | 51 (47 to 54) | 40 (36 to 44) | 104 (98 to 113) | 647 (613 to 687) | 3,465 (1,969 to 3,764) | 1,034 (973 to 1,199) | level, bernel leads |
| mmap and munmap a page | 175 (167 to 197) | 860 (782 to 904) | 840 (787 to 916) | 757 (683 to 844) | 702 (665 to 763) | 1,569 (1,476 to 1,708) | 13,531 (11,108 to 15,984) | 7,874 (5,293 to 20,119) | fastest |
| same, touching it | 633 (596 to 671) | 2,280 (2,114 to 2,389) | 2,246 (2,054 to 2,339) | 2,201 (1,959 to 2,574) | 2,105 (2,009 to 2,716) | 3,116 (2,926 to 3,411) | 25,989 (21,306 to 33,105) | 49,006 (43,908 to 50,888) | fastest |
| page fault, 4 KiB | 391 (356 to 429) | 619 (558 to 695) | 605 (551 to 660) | 518 (483 to 597) | 2,680 (653 to 2,818) | 1,495 (1,414 to 1,648) | 1,525 (1,256 to 1,924) | 17,366 (16,063 to 19,204) | fastest |
| unmap a touched page | 4.2 (3.9 to 4.6) | 71 (66 to 77) | 69 (66 to 75) | 54 (51 to 60) | 7.2 (5.5 to 9.5) | 70 (66 to 81) | 87 (62 to 167) | 26 (18 to 33) | fastest |
| pipe, one byte in and out | 157 (144 to 166) | 194 (183 to 206) | 191 (182 to 205) | 188 (176 to 251) | 414 (383 to 481) | 1,444 (1,383 to 1,532) | 4,986 (2,998 to 5,319) | 1,594 (1,540 to 1,708) | fastest |
| pipe, 64 KiB in and out | 1,407 (1,350 to 1,539) | 2,935 (2,798 to 3,160) | 2,861 (2,718 to 3,904) | 2,373 (2,173 to 3,033) | 1,640 (1,514 to 1,729) | 3,498 (3,396 to 3,780) | 7,160 (4,584 to 7,639) | 3,586 (3,267 to 3,931) | level, bernel leads |
| signal to itself, handled | 611 (572 to 652) | 905 (858 to 1,015) | 894 (846 to 949) | 778 (733 to 919) | 1,401 (1,333 to 1,536) | 1,728 (1,661 to 1,887) | 12,357 (6,153 to 13,134) | 4,283 (4,044 to 4,563) | fastest |
| thread, start and join | 10,825 (9,356 to 11,883) | 30,436 (21,353 to 32,182) | 29,565 (23,637 to 35,700) | 22,048 (19,734 to 31,741) | 64,586 (58,942 to 69,990) | 222,665 (205,603 to 252,780) | 84,797 (55,712 to 94,672) | 50,733 (46,605 to 55,126) | fastest |
| pipe, to a thread and back | 1,413 (1,324 to 1,618) | 17,731 (12,830 to 19,564) | 17,817 (12,769 to 18,801) | 28,568 (26,574 to 36,713) | 38,642 (2,286 to 51,228) | 3,864 (3,747 to 4,319) | 11,790 (5,703 to 12,746) | 4,819 (4,681 to 5,443) | fastest |
| fork, exit, wait | 24,113 (21,087 to 25,318) | 57,810 (36,674 to 74,134) | 58,645 (37,014 to 65,638) | 33,165 (30,432 to 54,074) | 93,834 (88,860 to 106,474) | - | 507,398 (367,804 to 605,973) | 225,668 (199,041 to 273,140) | fastest |
| vfork, exec, exit, wait | 36,095 (30,683 to 42,895) | 60,718 (50,510 to 69,982) | 63,289 (52,936 to 70,971) | 41,669 (40,224 to 58,050) | 108,959 (102,199 to 142,622) | - | 434,610 (355,072 to 568,484) | 400,849 (351,073 to 438,063) | level, bernel leads |
| fork with 64 MiB, exit, wait | 25,707 (21,592 to 30,592) | 735,501 (689,220 to 822,542) | 727,199 (710,215 to 835,467) | 596,232 (567,102 to 728,206) | 1,322,529 (1,097,370 to 1,650,682) | - | 372,647 (327,553 to 526,514) | 135,104 (89,069 to 207,767) | fastest |
<!-- end -->

## Start

The middle boot of nine, and the fastest and slowest in brackets, on the same machine. The clock starts right before QEMU, so its firmware and loading the kernel count for everyone. The script starts about 60 processes.

<!-- boots -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| start the machine, to the first program's first line, ms | 57 (53 to 66) | 872 (836 to 919) | - | 302 (284 to 320) | 506 (493 to 522) | 172 (166 to 182) | - | 47 (43 to 129) | level, gVisor, KVM leads |
| the same, to the end of a shell script, ms | 68 (62 to 74) | 860 (826 to 922) | - | 322 (307 to 331) | 517 (504 to 528) | - | - | - | fastest |
| memory in use after it, MiB | 24 (24 to 24) | 262 (252 to 271) | - | 187 (185 to 192) | 111 (111 to 111) | - | - | - | fastest |
<!-- end -->

On disk: bernel 1.9 MB, Unikraft 1.8, Asterinas 6.5, Ubuntu's Linux 17.1 compressed, the small Linux 29.4, or 9.0 compressed. gVisor's release takes 160 MB with its helpers.

## Files and sockets

Those are measured against Linux only, in tables of their own: [files](climb-files.md) and [sockets](climb-net.md). bernel is behind there in some rows too, mostly when many processors use the same thing.

## The machine and the versions

A virtual machine with 16 processors of an AMD EPYC and 32 GiB, with the kernels in QEMU 8.2.2 and KVM inside it, December 23, 2026. Each kernel is booted in turn, every round begins with another one, and a boot is done again when the host took more than 20 ms from it, whatever it had said.

| | Version |
|---|---|
| bernel | commit `0208b69`, built with Blood 0.0.20 |
| Ubuntu's Linux | 7.0.0-44 as it comes, and once more with `mitigations=off` |
| small Linux | 6.12.63 with Firecracker's guest configuration, plus PCI and a serial console. Its defenses are on |
| [Asterinas](https://github.com/asterinas/asterinas) | 0.19.0, `make kernel RELEASE_LTO=1 BOOT_PROTOCOL=pvh`, with one dependency held at the version of its own lock file |
| [Unikraft](https://unikraft.org) | 0.21.0, the kernel of its package `unikraft.org/base` |
| [gVisor](https://gvisor.dev) | release-20261223.0, on the machine itself, kept to 2 processors |

## Read these with care

- **bernel does less.** Its defenses against processor bugs are few. This processor needs few of them, so they cost Linux little here. bernel has no security modules and no tracing either, and far fewer drivers to set up at the start.
- **gVisor isn't a kernel to boot.** It runs as a process on the machine itself, so with one layer of virtualization less than all others, and its start is that of a process.
- **Unikraft runs one program and has no `fork`.** It is made for programs built into it, whose calls cost no more than a function. Here it runs an unmodified Linux program, like everybody else.
- **Asterinas** gets 4 GiB like all the others, because it didn't start with 1 GiB this way.
- **The linker decides some nanoseconds.** The first three rows and one byte through a pipe move by up to 8 ns for each copy when unrelated code moves.

## Left out

| | Why |
|---|---|
| Redox | runs programs built for it, not Linux programs, so not the same file |
| Maestro | not tried yet. It is written for its own disk image |
| Kerla | its last release is from 2021 |

## Again

    tools/build.sh && tools/archive.sh && bench/archive.sh
    bench/boot.py 9 2,4G > out/boot.jsonl && bench/rivals.py 9 && bench/bars.py out/rivals.json out/boot.jsonl

`bench/rivals.py` says where it looks for the other kernels.
