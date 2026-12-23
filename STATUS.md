# Status

**A shell runs from a real disk, with a terminal to type on**, and programs with shared libraries run beside static ones. Next: what a service manager needs as the first process, then the network.

## Works

- PVH boot under QEMU with KVM and with plain emulation, on all processors
- UEFI boot from a USB stick, so far only in QEMU: a console on the screen, USB and PS/2 keyboards, NVMe and SATA disks, Intel's and Realtek's network cards, restart and power off, and a report about the machine. [docs/metal.md](docs/metal.md)
- memory map, frame allocator, page tables with 4 KiB, 2 MiB and 1 GiB pages, write or execute but never both
- exceptions, a 250 Hz timer on every processor, and a panic that names the source line and the callers
- queued spin locks, sleeping mutexes, wait queues, timed sleep
- threads on every processor, with stealing and time slices for programs
- descriptors, pipes, and read-only files from the archive the loader passes
- files and memory together: `mmap` of files, private and shared, `mremap`, `madvise`, and pages that go away when a file is cut
- up to 65,530 memory areas per program
- locks that keep working when the host pauses processors (KVM)
- terminals: the serial console one can type on, and pseudoterminals, with line editing, echo, job control and hang-up
- `epoll`, `eventfd`, `timerfd`, `signalfd`, `rt_sigtimedwait`, `alarm` and `setitimer`, and `prctl` as far as service managers need it
- `/proc`: processes with their threads, descriptors, memory and mounts, and the figures `ps`, `top` and `free` read
- users and groups, set-user-id programs, and who may signal whom
- processor time, counted at every tick, and load averages
- robust futexes
- limits (`setrlimit`) for open files, stack, memory, file size, processes and processor time, kept where these are given out
- `clone3`, brothers instead of children, and other exit signals; `select` and `pselect6`
- sleep to within some 15 microseconds, and page faults of many threads at once
- the time of day, from the PC's clock
- a script as the first program
- a watchdog for stuck processors
- programs, static or with glibc's loader and shared libraries, built with musl, glibc or [blibc](https://github.com/maria-rcks/blibc)
- `fork` with copy-on-write, `vfork`, `execve` with scripts, threads, `wait4`, process groups and sessions
- signals with handlers, masks, stops, alternate stacks and restarted calls; futexes; `poll`
- areas, demand paging, `mmap`, `munmap`, `mprotect` and `brk` for anonymous memory, private or shared with children
- about 190 system calls
- ext4 on virtio disks, read and written, with its journal: what `mke2fs` makes today, 4 KiB blocks only. Either system can recover the other's disk
- a page cache for all files, `tmpfs`, `/dev` with the simple devices, hard and symbolic links, and paths walked without a lock
- a root on a disk (`root=/dev/vda`, writable with `rw`), `chroot`, `pivot_root`, bind mounts, moving, remounting and lazy unmounting, as Linux 7 does them
- Unix sockets: streams, datagrams and sequenced packets, names in the file system and abstract ones, passing descriptors and credentials, time limits. Sockets that only hold each other in messages are found and freed
- UDP and TCP over IPv4 and IPv6 within the machine: ports, `SO_REUSEPORT`, lost packets sent again with selective acknowledgment, half-closed connections, keepalive, time limits
- virtio network cards, with ARP, IPv4, answers to `ping`, UDP and TCP to other machines, and addresses and routes by the old calls (`ifconfig`, `route`)
- `readv`, `writev` and their four relatives; up to 4 KiB is written in one go, so lines of two programs don't mix

## Not there yet

- no `/sys`, no IPv6 over a card, no `ip` and no DHCP: [docs/network.md](docs/network.md) has the plan
- of files: `fallocate`, extended attributes, file locks, `inotify`, and FIFOs; `nosuid`, `nodev` and `noexec` are accepted but do nothing yet
- `timer_create`, real-time signals that queue, priorities, `waitid`, namespaces and control groups

## Checked

| Command | What it does |
|---|---|
| `test/boot.sh` | boots 15 machines, with 1 to 16 processors and up to 8 GiB; eight die on purpose, two of them by running a data page |
| `test/programs.sh` | programs that work, programs that must be stopped for breaking a memory rule, both fuzzers, crowds of processes and threads on up to 16 processors, and output compared with Linux for a dozen programs, two of them shell scripts |
| `test/bench.sh`, `bench/boot.py`, `bench/churn.c` | times against Linux in the same machine: calls, boots, and threads that share a memory map |
| `test/crash.py` | cuts the power at every write of a run, see below. Needs root for loop mounts |
| `init=/disk -- stress 8 16 1`, with `DISK=` an ext4 image | 16 processes write, cut, rename and delete for 8 seconds, every byte compared, also after mounting again |
| `init=/names -- 25`, also with `ext4` and `DISK=` | 16 processes look names up while others rename, make and delete them |
| `test/root.sh` | boots a shell from an ext4 disk without an archive, changes its root and remounts, compared with Linux; the disk must be clean afterwards |
| `test/exchange.sh` | passes one disk back and forth between Linux and bernel, five kinds of ext4; each changes a good part of some 30,000 names and prints what it leaves, and the other must find the same |
| `init=/inet net=rough -- rough` | TCP over a line that loses 4% of the packets, doubles 4% and delays 10%, every byte checked |
| `init=/inet net=hostile -- hostile` | the same with an altered copy next to every packet: connections may break, the kernel may not |
| `test/wire.sh` | bernel and Linux on one cable, in every combination: datagrams, streams both ways, short connections, every byte checked. With `hostile`, bernel damages every frame it gets and must survive that |
| `test/netbench.sh` | sockets against Linux: [docs/climb-net.md](docs/climb-net.md) |
| `test/fsbench.sh` | what programs do with files, against Linux with ext4, XFS and `tmpfs`: [docs/climb-files.md](docs/climb-files.md) |
| `tools/run.sh threads=60 init=hello` | pipes, mutexes and timed sleep between many kernel threads, every byte checked |
| `tools/run.sh soak=300` with 16 processors | five minutes of contended locks, frames and timers; compares the clocks of the processors |
| `tools/run.sh fuzz=60 init=hello` | breaks program headers and hammers the memory calls against a model |

Every run counts frames, files, pipes and processes before and after, so a leak fails it. Long runs report how much time the host took from each processor.

The longest run so far, on 16 processors with 8 GiB: 150 seconds of contended locks and frames, 150 seconds of 144 kernel threads (1 TiB through pipes and 247 million mutex handovers, every byte and count right), then 192 programs with threads, with everything given back.

Not checked: real hardware, other loaders (Firecracker, Cloud Hypervisor), more than 16 processors.

**Power cuts.** QEMU logs every write and flush of a run whose steps each end in `fsync`, while another process keeps the journal busy. For every write, `test/crash.py` builds the disk that a cut there would leave, and with `--torn` also ones where only some of the writes since the last flush arrived. `e2fsck` must have nothing to repair beyond replaying the journal and finishing deleted files, and Linux must read every synced byte. 4,892 cuts from five runs, 1,052 of them recovered by bernel itself: nothing lost, nothing damaged. The test is known to notice mistakes: it fails when a flush is left out, when `fsync` returns early, when a file gets its blocks before their data, when freed blocks are used too soon, and when the journal forgets what was freed.

**Damaged disks.** A second machine breaks disk images at random, a few bytes to whole blocks, and lets programs work on them: 669,000 so far. The first ones found two bugs, a crash and an endless loop, both fixed; none since.

**Many at once.** 27 processes on three machines did 115,600 steps on ext4 with every byte checked. `e2fsck` found nothing, and Linux read the same files.

## Boot time against Linux

Milliseconds from starting QEMU to the first line the first program prints, and to the end of a shell script of about 60 processes. The middle of five boots each in turn, and the slowest in brackets, December 23, 2026. Same machine, same archive, direct kernel boot, nested KVM on an AMD EPYC. *Small Linux* is 6.12.63 with Firecracker's guest configuration, plus PCI and a serial console, as an uncompressed image. *Ubuntu* is its 7.0.0-44 as it comes. Both Linux kernels boot with `quiet` and their defenses against processor bugs on.

| | processors | memory | bernel | small Linux | Ubuntu |
|---|---|---|---|---|---|
| to the first program | 1 | 512 MiB | 53 (67) | 283 (292) | 835 (881) |
| | 2 | 512 MiB | 57 (63) | 272 (299) | 809 (898) |
| | 16 | 512 MiB | 71 (75) | 336 (373) | 932 (1003) |
| | 1 | 8 GiB | 54 (67) | 334 (352) | 999 (1233) |
| | 2 | 8 GiB | 54 (61) | 313 (338) | 865 (1213) |
| | 16 | 8 GiB | 67 (76) | 359 (390) | 927 (1124) |
| to the end of a script | 1 | 512 MiB | 68 (80) | 311 (330) | 836 (891) |
| | 2 | 512 MiB | 66 (72) | 308 (350) | 863 (959) |
| | 16 | 512 MiB | 85 (88) | 353 (363) | 926 (1136) |
| | 1 | 8 GiB | 68 (81) | 339 (432) | 874 (1191) |
| | 2 | 8 GiB | 66 (79) | 328 (400) | 896 (1004) |
| | 16 | 8 GiB | 81 (102) | 385 (396) | 1066 (1092) |
| MiB in use after it | 2 | 512 MiB | 11.6 | 52.0 | 100.3 |
| | 16 | 8 GiB | 21.9 | 313.0 | 346.0 |
| MiB on disk | | | 0.8 | 28.1, or 9.0 compressed | 16.3 compressed |

About 50 ms of every row are QEMU and its firmware. bernel's own part was 3 to 4 ms when it was last measured from inside, before ext4 came.

A boot is repeated when the host took more than 0.5% of its time. That is stricter for short boots, so bernel had 18 repeated, the small Linux 11 and Ubuntu 3. An earlier run without that rule gave the same picture.

Read these with care. bernel has far fewer drivers and features to set up, and no defenses against processor bugs yet. Its other processors join while the first program already runs; Linux waits for them. And a Linux tuned further than Firecracker's configuration would come closer. `bench/boot.py` makes these numbers, and [docs/climb.md](docs/climb.md) says how they came about.

## Against Linux

Nanoseconds each, the same static program in the same virtual machine (2 processors, 1 GiB, nested KVM on an AMD EPYC), nine boots each in turn, December 23, 2026. Linux is Ubuntu's 7.0.0-44. The middle boot, and the fastest and slowest in brackets.

| | bernel | Linux | Linux, `mitigations=off` |
|---|---|---|---|
| `getppid` | 35 (33 to 39) | 38 (37 to 41) | 39 (38 to 43) |
| `clock_gettime` as a system call | 64 (63 to 71) | 65 (63 to 68) | 68 (62 to 76) |
| a call that doesn't exist | 31 (30 to 32) | 35 (34 to 37) | 36 (34 to 42) |
| `mmap` and `munmap` of a page | 180 (176 to 187) | 700 (669 to 824) | 718 (652 to 1000) |
| the same, touching the page | 513 (506 to 541) | 1813 (1730 to 2009) | 1811 (1715 to 2215) |
| page fault, 4 KiB | 292 (277 to 371) | 523 (456 to 605) | 460 (436 to 650) |
| unmapping a touched page | 55 (52 to 61) | 59 (57 to 70) | 57 (55 to 61) |
| pipe, one byte in and out | 201 (195 to 217) | 156 (152 to 204) | 156 (151 to 162) |
| pipe, 64 KiB in and out | 1896 (1852 to 2075) | 2363 (2237 to 2710) | 2266 (2196 to 2741) |
| a signal to itself, handled | 651 (624 to 697) | 719 (714 to 823) | 721 (694 to 789) |
| thread, start and join | 11028 (10705 to 12217) | 25321 (20616 to 29525) | 20549 (17616 to 25730) |
| pipe, to a thread and back | 9140 (8974 to 10942) | 14007 (10409 to 16486) | 10605 (10391 to 15232) |
| `fork`, exit, wait | 24365 (21128 to 27290) | 32766 (28906 to 49696) | 32002 (29558 to 51009) |
| `vfork`, `execve`, exit, wait | 31557 (26071 to 38410) | 47507 (41733 to 57216) | 45322 (40584 to 54018) |
| `fork` with 64 MiB, exit, wait | 215214 (210000 to 233514) | 701091 (645271 to 768317) | 706964 (586919 to 829597) |

**One byte through a pipe is slower than on Linux**, by 29% here and 24% on a second machine. `getppid`, `clock_gettime` and unmapping a page are close: their ranges overlap or nearly do.

These replace an earlier table that nobody had checked for a busy host. It gave `fork` as 33 against 76 microseconds, a lead that didn't hold. Linux's `fork` has two speeds on these machines, around 30 and around 55 microseconds, and which one a boot gets changes the middle. A second machine measured the same way gave 33 against 58, and one byte through a pipe as 230 against 185. The table shows the machine where bernel's lead in `fork` is smaller. `test/bench.sh` now repeats every boot during which the host took more than 20 ms, for all kernels alike.

Read these with care. bernel does less per call: no accounting, no memory or process limits, no security modules, no tracing, and no mitigations for processor bugs. Some of the lead will go as those arrive. Mitigations cost Linux nothing visible here: the ranges of its two columns overlap in every row. Programs normally read the clock without a system call on Linux, and bernel can't do that yet.

## Known gaps

- ext4 refuses blocks of 1 and 2 KiB, encryption, inline data and the bitmap clusters of `bigalloc`. Files without extents (from ext2 and ext3) and disks with an unfinished orphan file can only be read.
- An indexed directory that grows while a program lists it may show a name twice or not at all.
- One lock covers all descriptors that wait in messages, and while the search for lost sockets runs, none can be sent or received. It gets at most one part in 32 of the time.
- TCP has no timestamps, congestion control only as in RFC 5681, and no urgent data. A flood of half-open connections is only limited, without cookies.
- Over a card: slower than Linux so far, one pair of queues and one thread, IPv4 only, and no datagrams longer than a packet, in or out. With Intel's cards it is untested. What was sent last keeps its memory until something else is sent or comes in.
- The options for multicast, for the largest packet on a path, and for errors of a UDP socket are missing or do nothing.
- A socket has no `SO_PEERPIDFD`, `SO_ATTACH_FILTER` or out-of-band bytes.
- Renames of folders, and from one folder to another, happen one at a time in the whole system.
- Files in `tmpfs` share half of the memory. `size=` is ignored, and names and empty files don't count.

- Root may do everything and nobody else anything special: there are no single capabilities, and calls that would give one up fail.
- `/proc` has no counts of page faults, switches or input and output, and network files are missing.
- Few mitigations for processor bugs. Against Meltdown programs get page tables of their own, tested only by forcing that on processors without the bug. Nothing keeps one program's branches from misleading another's. `DESIGN.md` says what exists.
- Forgetting page tables waits for every processor of a program, also one the host has paused.
- Changing a program's memory map takes the whole map alone; only page faults share it. A process has 512 descriptors.
- One lock covers the whole family of processes: `fork`, exit, `wait4` and sending signals.
- Shared anonymous memory is filled in whole at the first `fork`: 2.6 GiB of it take 6 to 7 seconds in a VM. Others run meanwhile.
- Small objects and thread stacks keep the memory they once took.
- On a processor without a deadline timer, timed sleep ends at the next tick, so up to 4 ms late.
- `timer_create` isn't there yet. Every change of what an `epoll` watches takes one lock for the whole system.
- A frame freed to a list never becomes part of a larger block again.
- The clock assumes a TSC that runs at one speed on all processors.
- With 16 processors on a 16-processor host, a tick can come up to about 30 ms late. The host's own count of the time it took explains most of those, not all.
- Console output waits for the serial port with the log locked and interrupts off, 64 bytes at a time.
- An NMI only stops a processor for a panic. Any other is a panic itself.

## Build and run

Needs Blood 0.0.20, clang, LLVM and lld 18, QEMU, and for the test programs `musl-gcc` and `cpio`.

    tools/build.sh && tools/archive.sh
    ARCHIVE=out/programs.cpio CPUS=4 tools/run.sh init=/hello
    test/boot.sh && test/programs.sh

To compare with Linux, put a kernel image at `out/vmlinuz`. To test blibc too, copy its `out/lib` to `out/blibc/lib` before `tools/archive.sh`.

On the command line: `quiet` prints less, `marks` shows where the boot's time went, `selftest` tests all processors first, `init=NAME` picks the program, ` -- ` at the end starts its arguments, `root=/dev/vda` takes the root from a disk, read-only unless there is also `rw`, `runs=N` repeats it, `trace` logs every system call, `everywhere` runs it on every processor, `stay` keeps the machine up, and `die=` with `panic`, `overflow`, `bounds`, `null`, `text`, `data`, `direct` or `stack` ends it that way.
