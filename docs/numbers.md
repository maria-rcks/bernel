# All numbers

bernel against other kernels that run Linux programs. Every kernel runs the same program, and the program checks every answer: a row whose calls didn't do what they should gets no number.

<!-- count -->
Of 18 rows bernel is fastest in 11, level in 7 and behind in 0, always against the best of all others. In 3 of the level ones somebody else has the better middle.
<!-- end -->

*Fastest* and *behind* mean that the ranges of all boots don't touch. Otherwise it is *level*, and the table says who has the better middle. How far the ranges spread depends on the hour: an earlier run on the same machine, with less noise, had bernel behind Asterinas in 64 KiB through a pipe and in unmapping a page.

## Calls

Nanoseconds each, less is better. The middle boot of nine, and the fastest and slowest in brackets. 2 processors, 4 GiB.

<!-- calls -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| getppid | 44 (41 to 58) | 56 (54 to 60) | 57 (52 to 63) | 46 (42 to 64) | 110 (101 to 138) | 702 (633 to 914) | 1,476 (1,421 to 2,527) | 602 (566 to 693) | level, bernel leads |
| clock_gettime call | 68 (63 to 88) | 89 (83 to 94) | 91 (85 to 99) | 87 (78 to 98) | 149 (136 to 156) | 701 (637 to 823) | 2,117 (1,528 to 2,695) | 741 (701 to 797) | level, bernel leads |
| unknown call | 41 (38 to 44) | 53 (50 to 55) | 53 (51 to 61) | 46 (39 to 51) | 110 (100 to 119) | 673 (602 to 799) | 2,703 (2,140 to 3,920) | 1,160 (1,025 to 1,406) | level, bernel leads |
| mmap and munmap a page | 183 (180 to 193) | 870 (839 to 921) | 908 (839 to 970) | 855 (771 to 1,347) | 768 (672 to 888) | 1,713 (1,479 to 2,335) | 15,676 (11,874 to 16,366) | 9,684 (5,263 to 21,377) | fastest |
| same, touching it | 652 (603 to 699) | 2,354 (2,212 to 2,441) | 2,450 (2,192 to 2,860) | 2,526 (2,057 to 3,009) | 2,350 (2,036 to 4,180) | 3,378 (2,966 to 3,546) | 35,882 (24,107 to 40,846) | 50,024 (47,161 to 60,027) | fastest |
| page fault, 4 KiB | 399 (367 to 413) | 640 (595 to 848) | 658 (595 to 825) | 586 (506 to 630) | 2,877 (699 to 3,342) | 1,652 (1,452 to 1,740) | 1,565 (1,465 to 1,784) | 18,456 (17,395 to 20,054) | fastest |
| unmap a touched page | 11.1 (10.1 to 12.0) | 73 (69 to 123) | 77 (71 to 107) | 60 (53 to 74) | 7.2 (6.3 to 10.2) | 80 (69 to 89) | 94 (74 to 145) | 31 (23 to 46) | level, Asterinas leads |
| pipe, one byte in and out | 152 (140 to 171) | 200 (188 to 307) | 209 (193 to 254) | 206 (191 to 223) | 441 (389 to 477) | 1,609 (1,399 to 1,753) | 5,093 (3,392 to 5,646) | 1,682 (1,636 to 1,764) | fastest |
| pipe, 64 KiB in and out | 1,833 (1,730 to 1,999) | 3,154 (2,839 to 4,678) | 3,088 (2,948 to 3,679) | 2,516 (2,286 to 2,650) | 1,744 (1,635 to 1,925) | 3,817 (3,524 to 5,084) | 7,301 (5,182 to 8,437) | 3,558 (3,493 to 3,742) | level, Asterinas leads |
| signal to itself, handled | 622 (575 to 712) | 936 (883 to 1,008) | 959 (901 to 1,244) | 841 (761 to 936) | 1,510 (1,331 to 1,569) | 1,923 (1,720 to 2,122) | 13,026 (7,012 to 13,351) | 4,565 (4,297 to 5,285) | fastest |
| thread, start and join | 10,936 (10,263 to 11,854) | 31,765 (22,136 to 40,695) | 31,252 (24,584 to 44,131) | 24,980 (20,657 to 33,278) | 75,546 (60,286 to 92,764) | 220,312 (184,836 to 271,593) | 93,360 (69,738 to 105,058) | 53,952 (48,793 to 65,260) | fastest |
| pipe, to a thread and back | 1,445 (1,339 to 1,545) | 15,051 (13,474 to 20,720) | 19,437 (13,833 to 20,992) | 30,215 (26,764 to 36,129) | 51,259 (2,584 to 54,877) | 4,182 (3,785 to 4,499) | 12,299 (6,916 to 13,214) | 5,184 (4,821 to 6,865) | fastest |
| fork, exit, wait | 23,329 (22,386 to 30,992) | 62,773 (35,894 to 78,302) | 64,992 (37,425 to 75,686) | 36,296 (31,947 to 61,261) | 108,117 (102,610 to 140,359) | - | 582,276 (395,202 to 637,350) | 227,022 (206,501 to 323,484) | fastest |
| vfork, exec, exit, wait | 35,156 (32,576 to 42,532) | 64,764 (48,967 to 75,250) | 70,955 (65,052 to 78,759) | 44,849 (40,024 to 66,632) | 135,200 (115,814 to 157,237) | - | 562,611 (384,964 to 630,771) | 403,178 (379,474 to 498,359) | level, bernel leads |
| fork with 64 MiB, exit, wait | 25,013 (23,535 to 30,626) | 745,163 (711,529 to 794,718) | 840,510 (743,824 to 1,037,462) | 638,540 (566,101 to 820,941) | 1,540,086 (1,160,036 to 1,822,884) | - | 506,175 (375,340 to 600,982) | 142,181 (95,312 to 215,092) | fastest |
<!-- end -->

## Start

The middle boot of nine, and the fastest and slowest in brackets, on the same machine. The clock starts right before QEMU, so its firmware and loading the kernel count for everyone. The script starts about 60 processes.

<!-- boots -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| start the machine, to the first program's first line, ms | 60 (55 to 69) | 928 (848 to 1,039) | - | 318 (279 to 326) | 523 (461 to 596) | 175 (172 to 185) | - | 55 (39 to 63) | level, gVisor, KVM leads |
| the same, to the end of a shell script, ms | 70 (58 to 85) | 968 (789 to 1,053) | - | 335 (315 to 366) | 551 (504 to 601) | - | - | - | fastest |
| memory in use after it, MiB | 24 (24 to 24) | 253 (250 to 264) | - | 187 (186 to 194) | 111 (111 to 111) | - | - | - | fastest |
<!-- end -->

On disk: bernel 1.9 MB, Unikraft 1.8, Asterinas 6.5, Ubuntu's Linux 17.1 compressed, the small Linux 29.4, or 9.0 compressed. gVisor's release takes 160 MB with its helpers.

## Files and sockets

Those are measured against Linux only, in tables of their own: [files](climb-files.md) and [sockets](climb-net.md). bernel is behind there in some rows too, mostly when many processors use the same thing.

## The machine and the versions

A virtual machine with 16 processors of an AMD EPYC and 32 GiB, with the kernels in QEMU 8.2.2 and KVM inside it, December 23, 2026. Each kernel is booted in turn, every round begins with another one, and a boot is done again when the host took more than 20 ms from it, whatever it had said.

| | Version |
|---|---|
| bernel | commit `2355263`, built with Blood 0.0.20 |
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
