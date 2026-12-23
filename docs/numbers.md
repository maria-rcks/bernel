# All numbers

bernel against other kernels that run Linux programs. Every kernel runs the same program, and the program checks every answer: a row whose calls didn't do what they should gets no number.

<!-- count -->
Of 18 rows bernel is fastest in 11, level in 3 and behind in 4, always against the best of all others.
<!-- end -->

*Fastest* and *behind* mean that the ranges of all boots don't touch. Otherwise it is *level*.

## Calls

Nanoseconds each, less is better. The middle boot of nine, and the fastest and slowest in brackets. 2 processors, 4 GiB.

<!-- calls -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| getppid | 42 (41 to 44) | 52 (50 to 54) | 52 (50 to 63) | 42 (41 to 53) | 102 (100 to 105) | 641 (624 to 680) | 2,419 (1,317 to 2,528) | 557 (537 to 574) | level |
| clock_gettime call | 68 (66 to 69) | 84 (83 to 87) | 85 (83 to 88) | 78 (74 to 84) | 139 (135 to 146) | 658 (632 to 703) | 2,474 (1,418 to 2,610) | 706 (686 to 761) | fastest |
| unknown call | 39 (36 to 41) | 50 (48 to 50) | 50 (48 to 57) | 39 (37 to 40) | 103 (99 to 107) | 635 (629 to 666) | 3,644 (1,940 to 3,792) | 1,072 (979 to 1,166) | level |
| mmap and munmap a page | 179 (174 to 184) | 823 (792 to 906) | 821 (771 to 907) | 772 (686 to 836) | 699 (673 to 713) | 1,569 (1,543 to 1,611) | 14,706 (11,084 to 15,808) | 15,338 (5,286 to 20,088) | fastest |
| same, touching it | 622 (607 to 640) | 2,185 (2,114 to 2,251) | 2,180 (2,050 to 2,336) | 2,242 (1,766 to 2,462) | 2,172 (2,096 to 2,220) | 3,080 (3,008 to 3,119) | 34,072 (20,908 to 35,872) | 49,036 (44,950 to 53,104) | fastest |
| page fault, 4 KiB | 373 (360 to 402) | 600 (562 to 644) | 598 (558 to 644) | 517 (487 to 556) | 2,719 (2,580 to 2,913) | 1,469 (1,436 to 1,512) | 1,508 (1,122 to 1,766) | 17,572 (16,198 to 17,971) | fastest |
| unmap a touched page | 10.5 (10.0 to 14.3) | 69 (67 to 70) | 68 (66 to 74) | 53 (52 to 56) | 6.3 (5.7 to 9.7) | 72 (70 to 76) | 124 (55 to 136) | 30 (21 to 38) | **behind** Asterinas |
| pipe, one byte in and out | 142 (139 to 147) | 189 (184 to 209) | 190 (181 to 198) | 184 (178 to 194) | 405 (389 to 412) | 1,447 (1,404 to 1,462) | 5,295 (3,014 to 5,354) | 1,594 (1,499 to 1,649) | fastest |
| pipe, 64 KiB in and out | 1,738 (1,694 to 1,840) | 2,847 (2,780 to 2,907) | 2,843 (2,754 to 3,440) | 2,297 (2,205 to 2,442) | 1,617 (1,500 to 1,640) | 3,530 (3,432 to 3,569) | 7,430 (4,648 to 7,583) | 3,404 (3,235 to 4,302) | **behind** Asterinas |
| signal to itself, handled | 585 (573 to 600) | 880 (854 to 908) | 890 (854 to 928) | 760 (745 to 790) | 1,403 (1,344 to 1,417) | 1,741 (1,713 to 1,779) | 12,902 (6,136 to 13,347) | 4,241 (3,971 to 4,424) | fastest |
| thread, start and join | 10,818 (9,845 to 11,395) | 22,218 (20,916 to 32,869) | 30,127 (21,800 to 32,405) | 29,068 (18,928 to 31,686) | 62,085 (57,627 to 76,770) | 190,731 (185,799 to 220,374) | 90,321 (55,990 to 92,502) | 52,220 (43,062 to 54,657) | fastest |
| pipe, to a thread and back | 1,359 (1,328 to 1,422) | 13,409 (12,614 to 18,791) | 17,852 (12,343 to 18,856) | 32,127 (28,711 to 35,633) | 39,603 (2,388 to 46,156) | 3,932 (3,705 to 4,032) | 12,296 (5,866 to 13,498) | 4,861 (4,518 to 5,077) | fastest |
| fork, exit, wait | 21,277 (19,584 to 23,002) | 46,750 (33,720 to 71,269) | 60,620 (34,107 to 65,307) | 53,475 (47,835 to 55,442) | 95,928 (91,873 to 104,815) | - | 538,694 (352,061 to 571,911) | 230,208 (186,013 to 242,725) | fastest |
| vfork, exec, exit, wait | 38,015 (31,502 to 40,197) | 63,299 (46,128 to 77,116) | 66,669 (44,633 to 70,884) | 54,118 (39,563 to 55,281) | 116,157 (95,509 to 153,994) | - | 534,352 (370,364 to 559,263) | 408,846 (352,530 to 437,802) | level |
| fork with 64 MiB, exit, wait | 357,817 (351,545 to 362,766) | 700,573 (675,567 to 761,891) | 733,790 (667,006 to 775,473) | 623,569 (564,302 to 650,900) | 1,352,915 (1,058,515 to 1,553,400) | - | 478,389 (339,456 to 523,566) | 143,295 (95,415 to 231,877) | **behind** gVisor, KVM |
<!-- end -->

## Start

The middle boot of nine, and the fastest and slowest in brackets, on the same machine. The clock starts right before QEMU, so its firmware and loading the kernel count for everyone. The script starts about 60 processes.

<!-- boots -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| start the machine, to the first program's first line, ms | 56 (50 to 67) | 809 (761 to 886) | - | 274 (265 to 339) | 482 (466 to 509) | 167 (164 to 183) | - | 40 (36 to 47) | **behind** gVisor, KVM |
| the same, to the end of a shell script, ms | 61 (58 to 66) | 835 (794 to 986) | - | 308 (294 to 316) | 495 (470 to 514) | - | - | - | fastest |
| memory in use after it, MiB | 17.5 (17.5 to 17.5) | 265 (251 to 271) | - | 187 (184 to 190) | 111 (111 to 111) | - | - | - | fastest |
<!-- end -->

On disk: bernel 1.7 MB, Unikraft 1.8, Asterinas 6.5, Ubuntu's Linux 17.1 compressed, the small Linux 29.4, or 9.0 compressed. gVisor's release takes 160 MB with its helpers.

## Files and sockets

Those are measured against Linux only, in tables of their own: [files](climb-files.md) and [sockets](climb-net.md). bernel is behind there in some rows too, mostly when many processors use the same thing.

## The machine and the versions

A virtual machine with 16 processors of an AMD EPYC and 32 GiB, with the kernels in QEMU 8.2.2 and KVM inside it, December 23, 2026. Each kernel is booted in turn, every round begins with another one, and a boot is done again when the host took more than 20 ms from it, whatever it had said.

| | Version |
|---|---|
| bernel | commit `4576e6e`, built with Blood 0.0.20 |
| Ubuntu's Linux | 7.0.0-44 as it comes, and once more with `mitigations=off` |
| small Linux | 6.12.63 with Firecracker's guest configuration, plus PCI and a serial console. Its defenses are on |
| [Asterinas](https://github.com/asterinas/asterinas) | 0.19.0, `make kernel RELEASE_LTO=1 BOOT_PROTOCOL=pvh`, with one dependency held at the version of its own lock file |
| [Unikraft](https://unikraft.org) | 0.21.0, the kernel of its package `unikraft.org/base` |
| [gVisor](https://gvisor.dev) | release-20261223.0, on the machine itself, kept to 2 processors |

## Read these with care

- **bernel does less.** Its defenses against processor bugs are few. This processor needs few of them, so they cost Linux little here. bernel has no security modules, no tracing and no cgroups either, and far fewer drivers to set up at the start.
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
