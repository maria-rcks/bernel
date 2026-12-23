# All numbers

bernel against other kernels that run Linux programs. Every kernel runs the same program, and the program checks every answer: a row whose calls didn't do what they should gets no number.

<!-- count -->
Of 18 rows bernel is fastest in 13, level in 3 and behind in 2, always against the best of all others.
<!-- end -->

*Fastest* and *behind* mean that the ranges of all boots don't touch. Otherwise it is *level*.

## Calls

Nanoseconds each, less is better. The middle boot of nine, and the fastest and slowest in brackets. 2 processors, 4 GiB.

<!-- calls -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| getppid | 40 (38 to 43) | 51 (50 to 52) | 51 (50 to 52) | 40 (40 to 49) | 99 (98 to 101) | 623 (616 to 640) | 1,294 (1,261 to 2,439) | 536 (528 to 575) | level |
| clock_gettime call | 64 (63 to 69) | 82 (82 to 84) | 82 (81 to 84) | 78 (73 to 83) | 134 (133 to 136) | 639 (627 to 647) | 1,386 (1,352 to 2,496) | 677 (662 to 759) | fastest |
| unknown call | 38 (37 to 40) | 48 (47 to 49) | 48 (47 to 50) | 37 (36 to 43) | 100 (98 to 101) | 615 (608 to 632) | 1,880 (1,816 to 3,646) | 1,002 (950 to 1,046) | level |
| mmap and munmap a page | 174 (172 to 179) | 794 (775 to 828) | 788 (765 to 802) | 689 (633 to 754) | 668 (662 to 681) | 1,511 (1,492 to 1,558) | 10,630 (10,437 to 13,867) | 6,756 (5,311 to 16,346) | fastest |
| same, touching it | 603 (598 to 619) | 2,122 (2,059 to 2,144) | 2,063 (1,932 to 2,153) | 1,936 (1,662 to 2,358) | 2,086 (2,044 to 3,309) | 2,965 (2,939 to 3,087) | 20,447 (19,904 to 32,695) | 45,865 (42,028 to 49,312) | fastest |
| page fault, 4 KiB | 357 (355 to 364) | 590 (549 to 616) | 568 (545 to 607) | 494 (475 to 548) | 2,533 (1,163 to 2,618) | 1,426 (1,416 to 1,484) | 1,289 (1,067 to 1,525) | 16,060 (15,509 to 18,406) | fastest |
| unmap a touched page | 9.9 (9.6 to 10.4) | 67 (66 to 68) | 66 (65 to 68) | 52 (51 to 54) | 5.7 (5.5 to 8.0) | 69 (65 to 71) | 62 (55 to 123) | 19.6 (15.6 to 34.8) | **behind** Asterinas |
| pipe, one byte in and out | 138 (136 to 140) | 184 (182 to 204) | 184 (183 to 196) | 178 (177 to 183) | 384 (382 to 389) | 1,377 (1,355 to 1,416) | 2,972 (2,916 to 5,341) | 1,518 (1,508 to 1,556) | fastest |
| pipe, 64 KiB in and out | 1,691 (1,647 to 1,734) | 2,752 (2,737 to 2,882) | 2,768 (2,735 to 2,815) | 2,196 (2,178 to 2,283) | 1,510 (1,454 to 1,587) | 3,386 (3,339 to 3,501) | 4,624 (4,489 to 7,503) | 3,267 (3,230 to 3,326) | **behind** Asterinas |
| signal to itself, handled | 562 (553 to 571) | 852 (844 to 874) | 849 (846 to 868) | 734 (728 to 765) | 1,330 (1,321 to 1,354) | 1,671 (1,642 to 1,698) | 6,026 (5,823 to 13,266) | 3,987 (3,935 to 4,073) | fastest |
| thread, start and join | 10,417 (9,385 to 10,875) | 28,589 (20,140 to 36,761) | 21,223 (20,484 to 30,136) | 27,522 (18,820 to 29,610) | 58,997 (45,668 to 71,122) | 182,021 (172,337 to 204,632) | 53,025 (50,932 to 88,727) | 44,788 (42,379 to 48,853) | fastest |
| pipe, to a thread and back | 1,289 (1,274 to 1,307) | 17,168 (12,304 to 18,009) | 12,512 (12,333 to 18,092) | 30,154 (24,422 to 33,650) | 39,164 (2,285 to 45,756) | 3,744 (3,696 to 3,865) | 5,623 (5,444 to 12,538) | 4,524 (4,454 to 4,841) | fastest |
| fork, exit, wait | 20,308 (18,927 to 20,957) | 56,256 (31,933 to 64,877) | 33,585 (33,047 to 66,045) | 50,317 (29,016 to 56,297) | 92,977 (86,337 to 95,737) | - | 362,884 (339,626 to 545,440) | 206,809 (198,400 to 230,979) | fastest |
| vfork, exec, exit, wait | 35,028 (30,063 to 37,071) | 46,271 (44,938 to 65,534) | 46,908 (43,351 to 67,372) | 38,992 (37,490 to 54,818) | 100,048 (91,302 to 126,561) | - | 387,555 (343,201 to 548,542) | 354,573 (330,558 to 389,820) | fastest |
| fork with 64 MiB, exit, wait | 21,953 (20,927 to 23,057) | 673,256 (656,070 to 867,076) | 664,482 (658,788 to 718,073) | 559,389 (547,878 to 630,762) | 1,136,402 (1,051,112 to 1,423,909) | - | 334,460 (279,031 to 509,014) | 161,679 (98,727 to 193,228) | fastest |
<!-- end -->

## Start

The middle boot of nine, and the fastest and slowest in brackets, on the same machine. The clock starts right before QEMU, so its firmware and loading the kernel count for everyone. The script starts about 60 processes.

<!-- boots -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| start the machine, to the first program's first line, ms | 59 (51 to 61) | 833 (800 to 899) | - | 284 (277 to 302) | 489 (479 to 508) | 166 (162 to 172) | - | 42 (38 to 52) | level |
| the same, to the end of a shell script, ms | 65 (61 to 78) | 838 (773 to 878) | - | 316 (295 to 331) | 498 (452 to 521) | - | - | - | fastest |
| memory in use after it, MiB | 17.5 (17.5 to 17.5) | 253 (251 to 267) | - | 187 (186 to 193) | 111 (111 to 111) | - | - | - | fastest |
<!-- end -->

On disk: bernel 1.7 MB, Unikraft 1.8, Asterinas 6.5, Ubuntu's Linux 17.1 compressed, the small Linux 29.4, or 9.0 compressed. gVisor's release takes 160 MB with its helpers.

## Files and sockets

Those are measured against Linux only, in tables of their own: [files](climb-files.md) and [sockets](climb-net.md). bernel is behind there in some rows too, mostly when many processors use the same thing.

## The machine and the versions

A virtual machine with 16 processors of an AMD EPYC and 32 GiB, with the kernels in QEMU 8.2.2 and KVM inside it, December 23, 2026. Each kernel is booted in turn, every round begins with another one, and a boot is done again when the host took more than 20 ms from it, whatever it had said.

| | Version |
|---|---|
| bernel | commit `d858069`, built with Blood 0.0.20 |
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
