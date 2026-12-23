# Status

**A static busybox shell runs scripts**, with pipes, background jobs and traps. Next: the same from a real disk, with a terminal.

## Works

- PVH boot under QEMU with KVM and with plain emulation, on all processors
- memory map, frame allocator, page tables with 4 KiB, 2 MiB and 1 GiB pages, write or execute but never both
- exceptions, a 250 Hz timer on every processor, and a panic that names the source line and the callers
- queued spin locks, sleeping mutexes, wait queues, timed sleep
- threads on every processor, with stealing and time slices for programs
- descriptors, pipes, and read-only files from the archive the loader passes
- files and memory together: `mmap` of files, private and shared, `mremap`, `madvise`, and pages that go away when a file is cut
- up to 65,530 memory areas per program
- locks that keep working when the host pauses processors (KVM)
- a watchdog for stuck processors
- programs, static or with glibc's loader and shared libraries, built with musl, glibc or [blibc](https://github.com/maria-rcks/blibc)
- `fork` with copy-on-write, `vfork`, `execve` with scripts, threads, `wait4`, process groups and sessions
- signals with handlers, masks, stops, alternate stacks and restarted calls; futexes; `poll`
- areas, demand paging, `mmap`, `munmap`, `mprotect` and `brk` for anonymous memory, private or shared with children
- about 125 system calls
- ext4 on virtio disks, read and written, with its journal: what `mke2fs` makes today, 4 KiB blocks only. Either system can recover the other's disk
- a page cache for all files, `tmpfs`, `/dev` with the simple devices, mounts, hard and symbolic links, and paths walked without a lock

## Not there yet

- no terminal and no input, no `/proc` or `/sys`, no `epoll`, no sockets and no network
- of files: `fallocate`, extended attributes, file locks, `inotify`, FIFOs, remounting and bind mounts
- timers that send signals (`alarm`, `setitimer`, `timer_create`), real-time signals that queue, robust futexes, priorities
- `CLOCK_REALTIME` counts from boot, but files get the real time
- user and group ids are always 0

## Checked

| Command | What it does |
|---|---|
| `test/boot.sh` | boots 15 machines, with 1 to 16 processors and up to 8 GiB; eight die on purpose, two of them by running a data page |
| `test/programs.sh` | programs that work, programs that must be stopped for breaking a memory rule, both fuzzers, crowds of processes and threads on up to 16 processors, and output compared with Linux for six programs, one of them a shell script |
| `test/bench.sh`, `bench/boot.py` | times against Linux in the same machine |
| `test/crash.py` | cuts the power at every write of a run, see below. Needs root for loop mounts |
| `init=/disk -- stress 8 16 1`, with `DISK=` an ext4 image | 16 processes write, cut, rename and delete for 8 seconds, every byte compared, also after mounting again |
| `init=/names -- 25`, also with `ext4` and `DISK=` | 16 processes look names up while others rename, make and delete them |
| `test/fsbench.sh` | what programs do with files, against Linux with ext4, XFS and `tmpfs`: [docs/climb-files.md](docs/climb-files.md) |
| `tools/run.sh threads=60 init=hello` | pipes, mutexes and timed sleep between many kernel threads, every byte checked |
| `tools/run.sh soak=300` with 16 processors | five minutes of contended locks, frames and timers; compares the clocks of the processors |
| `tools/run.sh fuzz=60 init=hello` | breaks program headers and hammers the memory calls against a model |

Every run counts frames, files, pipes and processes before and after, so a leak fails it. Long runs report how much time the host took from each processor.

The longest run so far, on 16 processors with 8 GiB: 150 seconds of contended locks and frames, 150 seconds of 144 kernel threads (1 TiB through pipes and 247 million mutex handovers, every byte and count right), then 192 programs with threads, with everything given back.

Not checked: real hardware, other loaders (Firecracker, Cloud Hypervisor), more than 16 processors.

**Power cuts.** QEMU logs every write and flush of a run whose steps each end in `fsync`, while another process keeps the journal busy. For every write, `test/crash.py` builds the disk that a cut there would leave, and with `--torn` also ones where only some of the writes since the last flush arrived. `e2fsck` must have nothing to repair beyond replaying the journal and finishing deleted files, and Linux must read every synced byte. 4,892 cuts from five runs, 1,052 of them recovered by bernel itself: nothing lost, nothing damaged. The test is known to notice mistakes: it fails when a flush is left out, when `fsync` returns early, when a file gets its blocks before their data, when freed blocks are used too soon, and when the journal forgets what was freed.

**Many at once.** 27 processes on three machines did 115,600 steps on ext4 with every byte checked. `e2fsck` found nothing, and Linux read the same files.

## Boot time against Linux

Milliseconds from starting QEMU to the first line the first program prints, and to the end of a shell script of about 60 processes. The middle of five boots each in turn, and the slowest in brackets, December 23, 2026. Same machine, same archive, direct kernel boot, nested KVM on an AMD EPYC. *Small Linux* is 6.12.63 with Firecracker's guest configuration, plus PCI and a serial console, as an uncompressed image. *Ubuntu* is its 7.0.0-44 as it comes. Both Linux kernels boot with `quiet` and their defenses against processor bugs on.

| | processors | memory | bernel | small Linux | Ubuntu |
|---|---|---|---|---|---|
| to the first program | 1 | 512 MiB | 54 (91) | 290 (312) | 840 (927) |
| | 2 | 512 MiB | 58 (70) | 258 (278) | 821 (882) |
| | 16 | 512 MiB | 71 (75) | 330 (345) | 929 (1045) |
| | 1 | 8 GiB | 58 (66) | 345 (463) | 1181 (1545) |
| | 2 | 8 GiB | 55 (62) | 305 (342) | 911 (1012) |
| | 16 | 8 GiB | 67 (76) | 343 (390) | 920 (1180) |
| to the end of a script | 1 | 512 MiB | 68 (73) | 301 (312) | 833 (991) |
| | 2 | 512 MiB | 67 (81) | 316 (327) | 825 (913) |
| | 16 | 512 MiB | 79 (84) | 334 (343) | 946 (1088) |
| | 1 | 8 GiB | 71 (91) | 334 (360) | 974 (1472) |
| | 2 | 8 GiB | 68 (77) | 328 (368) | 880 (1032) |
| | 16 | 8 GiB | 78 (87) | 373 (405) | 968 (1105) |
| MiB in use after it | 2 | 512 MiB | 11.6 | 51.8 | 102.6 |
| | 16 | 8 GiB | 21.9 | 308.4 | 344.7 |
| MiB on disk | | | 0.5 | 28.1, or 9.0 compressed | 16.3 compressed |

About 50 ms of every row are QEMU and its firmware. bernel's part is 3 to 4 ms.

Read these with care. bernel has far fewer drivers and features to set up, and no defenses against processor bugs yet. Its other processors join while the first program already runs; Linux waits for them. And a Linux tuned further than Firecracker's configuration would come closer. `bench/boot.py` makes these numbers, and [docs/climb.md](docs/climb.md) says how they came about.

## Against Linux

Nanoseconds each, the same static program in the same virtual machine (2 processors, 1 GiB, nested KVM on an AMD EPYC), three boots each in turn, December 23, 2026. Linux is Ubuntu's 7.0.0-44. The middle value, and the slowest boot in brackets.

| | bernel | Linux | Linux, `mitigations=off` |
|---|---|---|---|
| `getppid` | 66 (71) | 62 (70) | 64 (75) |
| `clock_gettime` as a system call | 80 (83) | 109 (116) | 116 (118) |
| a call that doesn't exist | 50 (50) | 57 (58) | 62 (62) |
| `mmap` and `munmap` of a page | 390 (393) | 1348 (1457) | 1264 (1398) |
| the same, touching the page | 950 (979) | 2596 (2909) | 2899 (3048) |
| page fault, 4 KiB | 495 (567) | 740 (831) | 785 (941) |
| unmapping a touched page | 90 (91) | 98 (121) | 108 (125) |
| pipe, one byte in and out | 296 (298) | 232 (299) | 323 (346) |
| pipe, 64 KiB in and out | 3330 (3465) | 3846 (4375) | 3665 (5419) |
| pipe, to a thread and back | 13129 (14585) | 22416 (24033) | 24201 (25868) |
| a signal to itself, handled | 1112 (1126) | 1266 (1268) | 1209 (1348) |
| thread, start and join | 15212 (17531) | 35029 (40002) | 42202 (46159) |
| `fork`, exit, wait | 33074 (34761) | 76166 (76738) | 85630 (92203) |
| `fork` with 64 MiB, exit, wait | 345591 (368267) | 1118010 (1162821) | 1253922 (1334172) |
| `vfork`, `execve`, exit, wait | 46106 (47972) | 88306 (93280) | 98769 (104485) |

Read these with care. bernel does less per call: no accounting, no memory or process limits, no security modules, no tracing, and no mitigations for processor bugs. It also finds programs in memory and not in a file system. Some of the lead will go as those arrive. Mitigations cost Linux nothing visible here: the differences between its two columns are within the noise. An earlier table came from another machine and can't be compared with this one. Programs normally read the clock without a system call on Linux, and bernel can't do that yet.

## Known gaps

- ext4 refuses blocks of 1 and 2 KiB, encryption, inline data and the bitmap clusters of `bigalloc`. Files without extents (from ext2 and ext3) and disks with an unfinished orphan file can only be read.
- An indexed directory that grows while a program lists it may show a name twice or not at all.
- Damaged disks are checked for at every step, but not fuzzed yet.
- Renames of folders, and from one folder to another, happen one at a time in the whole system.
- Files in `tmpfs` share half of the memory. `size=` is ignored, and names and empty files don't count.

- No mitigations for processor bugs such as Spectre and Meltdown.
- Forgetting page tables waits for every processor of a program, also one the host has paused.
- A program's memory has one mutex for all its areas. A process has 512 descriptors.
- One lock covers the whole family of processes: `fork`, exit, `wait4` and sending signals.
- Shared anonymous memory is filled in whole at the first `fork`.
- Small objects and thread stacks keep the memory they once took.
- Timed sleep ends at the next tick, so up to 4 ms late.
- A frame freed to a list never becomes part of a larger block again.
- The clock assumes a TSC that runs at one speed on all processors.
- With 16 processors on a 16-processor host, a tick can come up to about 30 ms late. The host's own count of the time it took explains most of those, not all.
- Console output waits for the serial port with the log locked and interrupts off.
- An NMI only stops a processor for a panic. Any other is a panic itself.

## Build and run

Needs Blood 0.0.19, clang, LLVM and lld 18, QEMU, and for the test programs `musl-gcc` and `cpio`.

    tools/build.sh && tools/archive.sh
    ARCHIVE=out/programs.cpio CPUS=4 tools/run.sh init=/hello
    test/boot.sh && test/programs.sh

To compare with Linux, put a kernel image at `out/vmlinuz`. To test blibc too, copy its `out/lib` to `out/blibc/lib` before `tools/archive.sh`.

On the command line: `quiet` prints less, `marks` shows where the boot's time went, `selftest` tests all processors first, `init=NAME` picks the program, ` -- ` at the end starts its arguments, `runs=N` repeats it, `trace` logs every system call, `everywhere` runs it on every processor, `stay` keeps the machine up, and `die=` with `panic`, `overflow`, `bounds`, `null`, `text`, `data`, `direct` or `stack` ends it that way.
