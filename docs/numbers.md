# All numbers

bernel compared against Ubuntu's Linux 7.0.0-44 on the current build (`c884537`), followed by the preserved multi-kernel comparison against five other systems from December 23, 2026 (`aca24ee`). Every kernel runs the same program, and the program checks every answer: a row whose calls didn't do what they should gets no number.

## Current build vs Ubuntu Linux (`c884537`, Dec 26, 2026)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="numbers-dark.svg">
  <img src="numbers-light.svg" alt="bernel c884537 vs Ubuntu Linux 7.0.0-44 summary: Calls and boot 17 fastest, 2 level, 0 lost; Sockets 18 won, 2 lost; Files 87 won, 23 lost. Highlights: Start the machine 85 ms vs 1.05 s (12.3x), Fork with 64 MiB 18.3 µs vs 737 µs (40.3x), Start and join a thread 4.9 µs vs 29.3 µs (5.93x), Start a program 21.4 µs vs 61.2 µs (2.86x), TCP 1-byte round-trip 2.4 µs vs 18.7 µs (7.55x), Page fault 337 ns vs 478 ns (1.42x), ext4 stat 1 of 100k x8 1.8 µs vs 253 ns (0.13x, loss), Unix 128 KiB one-way x16 70.4 GB/s vs 95.7 GB/s (0.71x, loss)." width="800">
</picture>

Across all 149 refreshed rows against Ubuntu's Linux 7.0.0-44 on this 8-vCPU AMD EPYC KVM virtual machine:

- **Calls & boot (19 rows, 2 CPUs, 4 GiB, 9 rounds):** 17 fastest, 2 level (`getppid` and `unknown call`, bernel leads on median), 0 behind.
- **Sockets (20 rows, 8 CPUs, 4 GiB, 3 rounds):** 18 won, **2 lost**.
- **Files, ext4 & tmpfs (110 rows, 8 CPUs, 4 GiB, 3 rounds):** 87 won, **23 lost**.

*Fastest* and *behind* in Calls & boot mean the ranges across all boots don't touch. In Sockets and Files, `test/fsbench.py` reports the median of per-round paired speed ratios (`bernel / Linux`), so a row is marked lost when that median paired ratio is below `1.00x`.

### Every loss (`c884537` vs Ubuntu Linux 7.0.0-44)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="losses-dark.svg">
  <img src="losses-light.svg" alt="All 25 benchmark rows where bernel c884537 loses to Ubuntu Linux 7.0.0-44 (23 files, 2 sockets), sorted worst first from ext4 stat 1 of 100k x8 at 0.13x (1.8 µs vs 253 ns) and ext4 sequential cached read x1 at 0.42x (8.2 vs 17.0 GB/s) up to ext4 random 4K cold read x8 at 0.98x (9.1 vs 8.9 µs)." width="800">
</picture>

### Calls (`c884537`, 2 CPUs, 4 GiB, 9 rounds)

Nanoseconds each, less is better. Middle boot of nine (eight for `mitigations=off`, which dropped round 1 due to host steal), with fastest and slowest in brackets.

| | bernel | Ubuntu's Linux | same, mitigations off | bernel |
|---|--:|--:|--:|---|
| getppid | 39 (37 to 55) | 43 (39 to 50) | 41 (40 to 44) | level, bernel leads |
| clock_gettime call | 52 (50 to 64) | 70 (67 to 79) | 70 (66 to 72) | fastest |
| unknown call | 33 (32 to 46) | 37 (35 to 40) | 37 (35 to 47) | level, bernel leads |
| mmap and munmap a page | 178 (166 to 276) | 772 (693 to 957) | 769 (722 to 879) | fastest |
| same, touching it | 544 (517 to 612) | 1,951 (1,754 to 2,280) | 1,940 (1,898 to 2,060) | fastest |
| page fault, 4 KiB | 337 (301 to 372) | 478 (457 to 666) | 563 (471 to 722) | fastest |
| unmap a touched page | 4.8 (3.6 to 6.3) | 61 (57 to 70) | 64 (60 to 97) | fastest |
| pipe, one byte in and out | 123 (119 to 152) | 168 (156 to 175) | 165 (158 to 177) | fastest |
| pipe, 64 KiB in and out | 1,427 (1,312 to 1,471) | 2,633 (2,493 to 2,773) | 2,697 (2,524 to 3,282) | fastest |
| signal to itself, handled | 537 (525 to 616) | 756 (713 to 796) | 756 (741 to 824) | fastest |
| thread, start and join | 4,935 (3,861 to 7,453) | 29,261 (21,371 to 37,708) | 29,570 (26,996 to 42,030) | fastest |
| pipe, to a thread and back | 1,203 (1,080 to 1,424) | 13,234 (11,006 to 16,891) | 15,584 (11,234 to 16,762) | fastest |
| fork, exit, wait | 14,163 (12,250 to 17,038) | 56,442 (36,926 to 70,288) | 46,553 (35,039 to 64,202) | fastest |
| vfork, exec, exit, wait | 21,356 (19,068 to 29,516) | 61,158 (44,383 to 77,685) | 66,508 (43,495 to 77,868) | fastest |
| fork with 64 MiB, exit, wait | 18,306 (13,882 to 25,239) | 737,268 (714,661 to 834,038) | 737,253 (628,121 to 831,393) | fastest |
| clock_gettime of the C library | 16.6 (16.0 to 17.7) | 20 (20 to 21) | 21 (20 to 22) | fastest |

### Start (`c884537`, 2 CPUs, 4 GiB, 9 rounds)

Middle boot of nine, with fastest and slowest in brackets. The clock starts right before QEMU, so firmware and kernel loading count for both kernels. The script starts about 60 processes.

| | bernel | Ubuntu's Linux | bernel |
|---|--:|--:|---|
| start the machine, to the first program's first line, ms | 85 (59 to 117) | 1,049 (907 to 1,209) | fastest |
| the same, to the end of a shell script, ms | 93 (84 to 184) | 1,143 (953 to 1,434) | fastest |
| memory in use after it, MiB | 24 (24 to 24) | 263 (250 to 266) | fastest |

### Sockets (`c884537`, 8 CPUs, 4 GiB, 3 rounds)

Loopback Unix, TCP and UDP via `test/netbench.sh -r 3 -t 2 -c 8`. 18 won, 2 lost (422 host stolen ticks across the run).

| | procs | bernel | Ubuntu's Linux | unit | ratio (range) | result |
|---|--:|--:|--:|---|--:|---|
| unix, there and back, 1 byte | x1 | 2,192 | 17,310 | ns | 7.72x (6.91 to 7.90) | won |
| tcp, there and back, 1 byte | x1 | 2,352 | 18,740 | ns | 7.55x (7.51 to 9.45) | won |
| udp, there and back, 1 byte | x1 | 1,944 | 19,080 | ns | 9.45x (8.07 to 10.84) | won |
| udp, to itself, 100 bytes | x1 | 199 | 1,101 | ns | 5.32x (4.76 to 5.54) | won |
| unix datagram, to itself, 100 bytes | x1 | 210 | 536 | ns | 2.55x (2.45 to 2.87) | won |
| unix, one way, 131072 bytes a call | x1 | 7,857 | 4,330 | MB/s | 1.70x (1.07 to 1.81) | won |
| tcp, one way, 131072 bytes a call | x1 | 8,114 | 5,271 | MB/s | 1.78x (1.54 to 1.88) | won |
| unix, one way, 1024 bytes a call | x1 | 3,166 | 1,364 | MB/s | 1.74x (1.48 to 7.44) | won |
| tcp, one way, 1024 bytes a call | x1 | 1,938 | 308 | MB/s | 5.63x (4.45 to 6.28) | won |
| tcp, join, a byte each way, close | x1 | 7,691 | 38,230 | ns | 4.97x (3.40 to 5.87) | won |
| unix, there and back, 1 byte | x16 | 338 | 623 | ns | 1.97x (1.53 to 1.98) | won |
| tcp, there and back, 1 byte | x16 | 366 | 1,107 | ns | 2.99x (2.90 to 3.14) | won |
| udp, there and back, 1 byte | x16 | 325 | 918 | ns | 2.82x (2.55 to 2.95) | won |
| udp, to itself, 100 bytes | x16 | 30.6 | 179 | ns | 5.64x (5.57 to 5.95) | won |
| unix datagram, to itself, 100 bytes | x16 | 29.4 | 74.5 | ns | 2.54x (2.10 to 2.80) | won |
| unix, one way, 131072 bytes a call | x16 | 70,420 | 95,700 | MB/s | 0.71x (0.65 to 0.91) | **behind** |
| tcp, one way, 131072 bytes a call | x16 | 38,670 | 22,480 | MB/s | 1.72x (1.23 to 1.72) | won |
| unix, one way, 1024 bytes a call | x16 | 16,400 | 6,986 | MB/s | 2.50x (1.58 to 2.86) | won |
| tcp, one way, 1024 bytes a call | x16 | 4,290 | 6,160 | MB/s | 0.76x (0.70 to 0.83) | **behind** |
| tcp, join, a byte each way, close | x16 | 1,929 | 5,539 | ns | 3.03x (2.76 to 3.75) | won |

### Files: all 23 losses (`c884537`, 8 CPUs, 4 GiB, 3 rounds)

ext4 and tmpfs via `test/fsbench.sh -r 3 -t 1 -c 8 -k 'bernel:ext4 linux:ext4 bernel:tmpfs linux:tmpfs'`. **87 won, 23 lost** across 110 rows (965 host stolen ticks across the run). Every losing row is listed below, sorted worst first; full optimization history and prior 16-CPU runs are in [climb-files.md](climb-files.md).

| fs | workload | procs | bernel | Ubuntu's Linux | unit | ratio (range) |
|---|---|--:|--:|--:|---|--:|
| ext4 | stat one of 100000 | x8 | 1,774 | 253 | ns | **0.13x** (0.13 to 0.58) |
| ext4 | read in order, cached | x1 | 8,249 | 16,970 | MB/s | **0.42x** (0.37 to 0.77) |
| tmpfs | read in order, first time | x1 | 6,643 | 13,770 | MB/s | **0.48x** (0.19 to 0.77) |
| tmpfs | read in order, cached | x1 | 7,093 | 12,350 | MB/s | **0.52x** (0.28 to 0.68) |
| tmpfs | append 4K | x8 | 529 | 299 | ns | **0.53x** (0.44 to 1.02) |
| tmpfs | create 100000 in one folder | x1 | 4,138 | 1,960 | ns | **0.54x** (0.37 to 0.64) |
| tmpfs | write in order over old, not safe yet | x8 | 4,666 | 8,523 | MB/s | **0.55x** (0.41 to 0.80) |
| ext4 | delete | x8 | 3,379 | 2,178 | ns | **0.64x** (0.53 to 0.66) |
| ext4 | read 4K anywhere, cached | x1 | 1,208 | 719 | ns | **0.67x** (0.54 to 0.92) |
| tmpfs | read 4K anywhere, cached | x8 | 247 | 208 | ns | **0.71x** (0.61 to 1.06) |
| tmpfs | read in order, first time | x8 | 15,660 | 20,990 | MB/s | **0.71x** (0.66 to 1.01) |
| ext4 | read in order, cached | x8 | 16,780 | 19,730 | MB/s | **0.76x** (0.59 to 1.49) |
| tmpfs | read 4K anywhere, cached | x1 | 1,495 | 924 | ns | **0.78x** (0.62 to 0.92) |
| tmpfs | stat one of 100000 | x1 | 1,678 | 1,312 | ns | **0.80x** (0.58 to 1.10) |
| tmpfs | write in order over old, not safe yet | x1 | 7,537 | 7,695 | MB/s | **0.84x** (0.32 to 1.13) |
| ext4 | write a new file, 1 MB at a time, safe | x1 | 1,306 | 1,304 | MB/s | **0.85x** (0.48 to 1.00) |
| tmpfs | delete 100000 from one folder | x1 | 3,654 | 3,358 | ns | **0.85x** (0.78 to 1.23) |
| tmpfs | write 4K anywhere | x8 | 1,694 | 1,763 | ns | **0.87x** (0.64 to 1.41) |
| ext4 | write 4K+fdatasync | x1 | 60,160 | 53,170 | ns | **0.88x** (0.78 to 2.71) |
| tmpfs | append 100 bytes | x8 | 34.3 | 29.2 | ns | **0.93x** (0.77 to 1.01) |
| ext4 | write in order over old, not safe yet | x1 | 8,338 | 9,320 | MB/s | **0.96x** (0.67 to 1.64) |
| tmpfs | open+close, one file for all | x8 | 200 | 191 | ns | **0.96x** (0.76 to 0.99) |
| ext4 | read 4K anywhere, cold | x8 | 9,109 | 8,935 | ns | **0.98x** (0.49 to 1.07) |

### Refresh environment and limitations

- **Machine:** 8-vCPU AMD EPYC KVM virtual machine, Linux host `7.0.0-44-generic`, QEMU/KVM nested virtualization, December 26, 2026.
- **Kernels compared:** `bernel` commit `c884537` (`out/bernel`, 2.0 MiB) against Ubuntu's Linux `7.0.0-44-generic` (`out/vmlinuz`, 17 MiB; plus `mitigations=off` for `bench/rivals.py`). Other kernels (`small Linux`, `Asterinas`, `Unikraft`, `gVisor`) were not installed on this machine, so their December 23 comparison is preserved in full below.
- **Not directly comparable to Dec 23:** This machine has 8 vCPUs instead of 16, and host steal was higher during `boot.py` (2.67% on bernel, 1.00% on Ubuntu Linux; 44 and 38 retries) and `fsbench.sh` (965 ticks). Compare `c884537` against Ubuntu Linux within the same run, not across machines.
- **bernel still does less than Linux:** Most CPU bug mitigations, security modules, tracing, and many drivers are absent.

---

## Historic multi-kernel results (Dec 23, 2026, `aca24ee`)

Preserved verbatim from the December 23, 2026 six-kernel run on a 16-vCPU AMD EPYC VM.

bernel against other kernels that run Linux programs. Every kernel runs the same program, and the program checks every answer: a row whose calls didn't do what they should gets no number.

<!-- count -->
Of 19 rows bernel is fastest in 12, level in 7 and behind in 0, always against the best of all others. In 2 of the level ones somebody else has the better middle.
<!-- end -->

*Fastest* and *behind* mean that the ranges of all boots don't touch. Otherwise it is *level*, and the table says who has the better middle. Asterinas has no number for the C library's clock, because its answers were wrong: a thread that had seen another one's time got an earlier one. It took about 9 ns.

### Calls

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

### Start

The middle boot of nine, and the fastest and slowest in brackets, on the same machine. The clock starts right before QEMU, so its firmware and loading the kernel count for everyone. The script starts about 60 processes.

<!-- boots -->
| | bernel | Ubuntu's Linux | same, mitigations off | small Linux | Asterinas | Unikraft | gVisor, systrap | gVisor, KVM | bernel |
|---|--:|--:|--:|--:|--:|--:|--:|--:|---|
| start the machine, to the first program's first line, ms | 62 (53 to 71) | 840 (800 to 947) | - | 293 (271 to 319) | 501 (469 to 519) | 173 (164 to 181) | - | 46 (39 to 70) | level, gVisor, KVM leads |
| the same, to the end of a shell script, ms | 70 (63 to 87) | 880 (789 to 986) | - | 315 (289 to 359) | 509 (465 to 567) | - | - | - | fastest |
| memory in use after it, MiB | 24 (24 to 24) | 253 (250 to 265) | - | 188 (185 to 190) | 111 (111 to 111) | - | - | - | fastest |
<!-- end -->

On disk: bernel 2.0 MB, Unikraft 1.8, Asterinas 6.5, Ubuntu's Linux 17.1 compressed, the small Linux 29.4, or 9.0 compressed. gVisor's release takes 160 MB with its helpers.

### Files and sockets

Those are measured against Linux only, in tables of their own: [files](climb-files.md) and [sockets](climb-net.md). bernel is behind there in some rows too, mostly when many processors use the same thing.

### The machine and the versions

A virtual machine with 16 processors of an AMD EPYC and 32 GiB, with the kernels in QEMU 8.2.2 and KVM inside it, December 23, 2026. Each kernel is booted in turn, every round begins with another one, and a boot is done again when the host took more than 20 ms from it, whatever it had said.

| | Version |
|---|---|
| bernel | commit `aca24ee`, built with Blood 0.0.20 |
| Ubuntu's Linux | 7.0.0-44 as it comes, and once more with `mitigations=off` |
| small Linux | 6.12.63 with Firecracker's guest configuration, plus PCI and a serial console. Its defenses are on |
| [Asterinas](https://github.com/asterinas/asterinas) | 0.19.0, `make kernel RELEASE_LTO=1 BOOT_PROTOCOL=pvh`, with one dependency held at the version of its own lock file |
| [Unikraft](https://unikraft.org) | 0.21.0, the kernel of its package `unikraft.org/base` |
| [gVisor](https://gvisor.dev) | release-20261223.0, on the machine itself, kept to 2 processors |

### Read these with care

- **bernel does less.** Its defenses against processor bugs are few. This processor needs few of them, so they cost Linux little here. bernel has no security modules and no tracing either, and far fewer drivers to set up at the start.
- **gVisor isn't a kernel to boot.** It runs as a process on the machine itself, so with one layer of virtualization less than all others, and its start is that of a process.
- **Unikraft runs one program and has no `fork`.** It is made for programs built into it, whose calls cost no more than a function. Here it runs an unmodified Linux program, like everybody else.
- **Asterinas** gets 4 GiB like all the others, because it didn't start with 1 GiB this way.
- **The linker decides some nanoseconds.** The first three rows and one byte through a pipe move by up to 8 ns for each copy when unrelated code moves.

### Left out

| | Why |
|---|---|
| Redox | runs programs built for it, not Linux programs, so not the same file |
| Maestro | not tried yet. It is written for its own disk image |
| Kerla | its last release is from 2021 |

### Again

    tools/build.sh && tools/archive.sh && bench/archive.sh
    bench/boot.py 9 2,4G > out/boot.jsonl && bench/rivals.py 9 && bench/bars.py out/rivals.json out/boot.jsonl

`bench/rivals.py` says where it looks for the other kernels.
