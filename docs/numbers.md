# All numbers

bernel against other kernels that run Linux programs. Every kernel runs the same program, and the program checks every answer: a row whose calls didn't do what they should gets no number.

<!-- count -->
Of 19 rows bernel is fastest in 12, level in 7 and behind in 0, always against the best of all others. In 2 of the level ones somebody else has the better middle.
<!-- end -->

*Fastest* and *behind* mean that the ranges of all boots don't touch. Otherwise it is *level*, and the table says who has the better middle. Asterinas has no number for the C library's clock, because its answers were wrong: a thread that had seen another one's time got an earlier one. It took about 9 ns.

## Calls

Nanoseconds each, less is better. The middle boot of nine, and the fastest and slowest in brackets. 2 processors, 4 GiB.

<!-- calls -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| getppid | 42 (39 to 57) | 53 (50 to 70) | 55 (49 to 58) | 44 (40 to 47) | 108 (98 to 111) | 664 (631 to 727) | 2,400 (1,334 to 2,556) | 580 (545 to 686) | level, bernel leads |
| clock_gettime call | 63 (60 to 70) | 87 (81 to 94) | 89 (81 to 95) | 81 (76 to 88) | 144 (133 to 152) | 680 (639 to 718) | 1,696 (1,418 to 2,692) | 729 (698 to 798) | fastest |
| unknown call | 40 (37 to 43) | 50 (46 to 61) | 51 (47 to 55) | 38 (34 to 42) | 107 (98 to 112) | 646 (606 to 699) | 3,506 (1,918 to 3,804) | 1,118 (1,021 to 1,293) | level, small Linux leads |
| mmap and munmap a page | 189 (179 to 209) | 832 (782 to 895) | 855 (780 to 932) | 792 (638 to 843) | 724 (667 to 750) | 1,579 (1,493 to 1,750) | 14,305 (11,027 to 16,484) | 7,455 (5,816 to 17,268) | fastest |
| same, touching it | 645 (613 to 733) | 2,262 (2,085 to 2,413) | 2,302 (2,096 to 2,414) | 2,313 (1,879 to 2,517) | 2,189 (2,007 to 2,273) | 3,075 (2,920 to 3,570) | 31,926 (21,781 to 36,865) | 48,274 (43,996 to 54,250) | fastest |
| page fault, 4 KiB | 401 (360 to 439) | 594 (575 to 647) | 628 (568 to 686) | 520 (477 to 602) | 2,615 (672 to 2,860) | 1,503 (1,414 to 1,650) | 1,601 (1,181 to 1,824) | 18,012 (16,246 to 20,699) | fastest |
| unmap a touched page | 4.4 (3.9 to 6.5) | 71 (67 to 75) | 72 (66 to 74) | 54 (51 to 60) | 7.7 (5.6 to 8.3) | 73 (68 to 79) | 113 (57 to 145) | 33 (19 to 40) | level, bernel leads |
| pipe, one byte in and out | 155 (147 to 171) | 193 (181 to 207) | 202 (183 to 212) | 188 (175 to 206) | 420 (388 to 436) | 1,450 (1,375 to 1,682) | 5,153 (3,039 to 5,438) | 1,638 (1,509 to 1,740) | fastest |
| pipe, 64 KiB in and out | 1,458 (1,376 to 1,531) | 3,074 (2,890 to 3,325) | 3,167 (2,877 to 3,273) | 2,505 (2,340 to 2,749) | 1,648 (1,482 to 1,770) | 3,548 (3,415 to 3,935) | 7,330 (4,614 to 8,069) | 3,507 (3,228 to 3,712) | level, bernel leads |
| signal to itself, handled | 594 (564 to 655) | 897 (850 to 977) | 944 (847 to 969) | 774 (731 to 847) | 1,449 (1,347 to 1,503) | 1,746 (1,690 to 1,867) | 12,469 (6,131 to 13,373) | 4,328 (4,011 to 4,793) | fastest |
| thread, start and join | 10,905 (9,713 to 11,897) | 30,453 (22,015 to 33,204) | 26,272 (21,880 to 31,424) | 21,800 (19,306 to 31,491) | 64,513 (50,395 to 76,207) | 200,735 (187,263 to 213,759) | 83,561 (56,517 to 92,687) | 53,014 (45,880 to 55,855) | fastest |
| pipe, to a thread and back | 1,412 (1,273 to 1,670) | 14,731 (13,070 to 20,452) | 17,364 (12,817 to 19,259) | 29,685 (26,948 to 36,225) | 41,802 (2,280 to 50,030) | 3,968 (3,727 to 4,274) | 11,517 (5,749 to 12,840) | 4,956 (4,545 to 5,414) | fastest |
| fork, exit, wait | 23,016 (20,970 to 25,299) | 42,682 (37,230 to 66,452) | 58,414 (36,542 to 71,192) | 34,174 (28,657 to 69,843) | 94,075 (85,906 to 107,517) | - | 511,670 (357,717 to 599,495) | 231,618 (210,789 to 274,610) | fastest |
| vfork, exec, exit, wait | 37,300 (31,191 to 42,219) | 51,883 (47,142 to 63,455) | 65,646 (49,141 to 74,234) | 41,732 (38,552 to 58,798) | 108,909 (75,231 to 152,281) | - | 501,926 (373,549 to 570,253) | 415,878 (344,191 to 485,912) | level, bernel leads |
| fork with 64 MiB, exit, wait | 25,258 (22,462 to 30,251) | 735,547 (662,341 to 747,870) | 748,250 (697,662 to 836,110) | 594,193 (551,387 to 688,551) | 1,259,811 (1,087,489 to 1,969,840) | - | 417,532 (332,626 to 539,216) | 146,207 (104,571 to 190,362) | fastest |
| clock_gettime of the C library | 20 (19 to 22) | 25 (23 to 26) | 25 (23 to 28) | 24 (22 to 28) | - | 691 (660 to 753) | 23 (22 to 25) | 22 (21 to 24) | level, bernel leads |
<!-- end -->

## Start

The middle boot of nine, and the fastest and slowest in brackets, on the same machine. The clock starts right before QEMU, so its firmware and loading the kernel count for everyone. The script starts about 60 processes.

<!-- boots -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| start the machine, to the first program's first line, ms | 62 (53 to 71) | 840 (800 to 947) | - | 293 (271 to 319) | 501 (469 to 519) | 173 (164 to 181) | - | 46 (39 to 70) | level, gVisor, KVM leads |
| the same, to the end of a shell script, ms | 70 (63 to 87) | 880 (789 to 986) | - | 315 (289 to 359) | 509 (465 to 567) | - | - | - | fastest |
| memory in use after it, MiB | 24 (24 to 24) | 253 (250 to 265) | - | 188 (185 to 190) | 111 (111 to 111) | - | - | - | fastest |
<!-- end -->

On disk: bernel 2.0 MB, Unikraft 1.8, Asterinas 6.5, Ubuntu's Linux 17.1 compressed, the small Linux 29.4, or 9.0 compressed. gVisor's release takes 160 MB with its helpers.

## Files and sockets

Those are measured against Linux only, in tables of their own: [files](climb-files.md) and [sockets](climb-net.md). bernel is behind there in some rows too, mostly when many processors use the same thing.

## The machine and the versions

A virtual machine with 16 processors of an AMD EPYC and 32 GiB, with the kernels in QEMU 8.2.2 and KVM inside it, December 23, 2026. Each kernel is booted in turn, every round begins with another one, and a boot is done again when the host took more than 20 ms from it, whatever it had said.

| | Version |
|---|---|
| bernel | commit `aca24ee`, built with Blood 0.0.20 |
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
