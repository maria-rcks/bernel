# Status

**A shell runs from a real disk, with a terminal to type on**, and programs with shared libraries run beside static ones. A whole Debian runs on it, with systemd as the first process and a login over the network.

## Works

- PVH boot under QEMU with KVM and with plain emulation, on all processors
- UEFI boot from a USB stick, so far only in QEMU: a console on the screen, USB and PS/2 keyboards, NVMe and SATA disks, restart and power off, and a report about the machine. Intel's and Realtek's network cards, for programs too. [docs/metal.md](docs/metal.md)
- memory map, frame allocator, page tables with 4 KiB, 2 MiB and 1 GiB pages, write or execute but never both
- exceptions, a 250 Hz timer on every processor, of which an idle one leaves out up to 11 ticks in a row, and a panic that names the source line and the callers
- queued spin locks, sleeping mutexes, wait queues, timed sleep
- threads on every processor, with stealing and time slices for programs. One that wakes and keeps within its share doesn't wait for the slices of others
- descriptors, pipes, and read-only files from the archive the loader passes
- files and memory together: `mmap` of files, private and shared, `mremap`, `madvise`, and pages that go away when a file is cut
- up to 65,530 memory areas per program
- private anonymous pages can be swapped to one dedicated virtio disk. `/proc/swaps`, `/proc/meminfo`, `/proc/vmstat`, `VmSwap` and `sysinfo` report capacity, use or transfers
- locks that keep working when the host pauses processors (KVM)
- terminals: the serial console one can type on, and pseudoterminals, with line editing, echo, job control and hang-up
- `epoll`, `eventfd`, `timerfd`, `signalfd`, `rt_sigtimedwait`, `alarm` and `setitimer`, and `prctl` as far as service managers need it
- `/proc`: processes with their threads, descriptors, memory and mounts, and the figures `ps`, `top` and `free` read
- users and groups, set-user-id programs, and who may signal whom
- a user and group for files alone, for each thread (`setfsuid`, `setfsgid`), and `access` for the real user
- who somebody logged in as, for each thread (`/proc/PID/loginuid`, `sessionid`), and programs that don't let others of their user look into them (`PR_SET_DUMPABLE`)
- processor time, counted at every tick, and load averages
- robust futexes
- limits (`setrlimit`) for open files, stack, memory, file size, processes and processor time, kept where these are given out
- `clone3`, brothers instead of children, and other exit signals; `select` and `pselect6`
- sleep to within some 15 microseconds, and page faults of many threads at once
- the time of day, from the PC's clock, and a page in every program that tells the time without a system call (the vDSO)
- a script as the first program
- a watchdog for stuck processors, which doesn't mistake one the host stopped for that: QEMU was stopped for 10 seconds in the middle of a long `fork`, and with four programs that compute
- programs, static or with glibc's loader and shared libraries, built with musl, glibc or [blibc](https://github.com/maria-rcks/blibc)
- `fork` with copy-on-write, `vfork`, `execve` with scripts, threads, `wait4`, process groups and sessions
- signals with handlers, masks, stops, alternate stacks and restarted calls; futexes; `poll`
- areas, demand paging, `mmap`, `munmap`, `mprotect` and `brk` for anonymous memory, private or shared with children
- control groups (`cgroup2`) with `cpu.weight`, `cpu.max`, `pids.max` and `memory.max`, told of the last process that ends, killed at once, and `clone3` straight into one
- timers that send signals, to a process or a thread (`timer_create`), with the count of those nobody heard
- nice values and the policy for idle work, by thread, and what programs ask about their scheduling
- threads that may only run on some processors (`sched_setaffinity`), and `getcpu`
- the priority of reads and writes (`ioprio_set`, `ioprio_get`) is kept, passed on to children and told again, but nothing goes by it: requests go to a disk in the order they come
- `pidfd_open`, `pidfd_send_signal`, a descriptor from `clone`, and `waitid`
- `membarrier`, `mlock`, `mincore`, and another process's memory with `process_vm_readv` and `process_vm_writev`
- about 230 system calls
- `sendfile` and `copy_file_range`, without a copy when a file goes to a TCP connection
- ext4 on virtio disks, read and written, with its journal: what `mke2fs` makes today, 4 KiB blocks only. Either system can recover the other's disk
- `fallocate` on ext4 and `tmpfs`: room ahead, also past the end, and holes; on ext4 zeros that keep their room, too. `lseek` finds data and holes, so `tar -S` and `cp` keep a sparse file sparse
- a page cache for all files, `tmpfs`, `/dev` with the simple devices, hard and symbolic links, and paths walked without a lock
- partitions, from a GPT or an MBR with its chain of logical ones, as `/dev/vda1` and on; `BLKRRPART` reads a changed table
- a root on a disk or a partition (`root=/dev/vda1` or `root=PARTUUID=...`, writable with `rw`), `chroot`, `pivot_root`, bind mounts, moving, remounting and lazy unmounting, as Linux 7 does them
- Unix sockets: streams, datagrams and sequenced packets, names in the file system and abstract ones, passing descriptors and credentials, time limits. Sockets that only hold each other in messages are found and freed
- UDP and TCP over IPv4 and IPv6 within the machine: ports, `SO_REUSEPORT`, lost packets sent again with selective acknowledgment, half-closed connections, keepalive, time limits
- virtio network cards, with ARP, IPv4, answers to `ping`, UDP and TCP to other machines, and addresses and routes by the old calls (`ifconfig`, `route`)
- `binfmt_misc`: files that start through another program by rules, and scripts whose interpreter is a script
- lists of sockets for `ss` and `lsof`: netlink's `SOCK_DIAG` with its filters, and `tcp`, `udp`, `raw`, `unix` and `sockstat` in `/proc/net`
- netlink for links, addresses, routes and neighbors, so `ip` and `getifaddrs` work; packet sockets and raw IPv4 sockets, so a DHCP client and `ping` do
- a program that runs can't be written to, nor one run that is open for writing
- locks on files: records of a process and of an open file, `flock`, waiting with a look for circles
- pipes with names in the file system, and pipes that hold as much as a program asks for, up to 2 MiB
- `inotify`, for files, directories and what is unmounted
- `fanotify` that only tells, for files, mounts and whole file systems, with ignored ones and the files it opens
- rings of keys: `add_key`, `request_key` and `keyctl` with the kinds `keyring`, `user` and `logon`, for threads, processes, sessions and users
- `readv`, `writev` and their four relatives; up to 4 KiB is written in one go, so lines of two programs don't mix

## Not there yet

- nothing in `/sys` but the place for control groups, no IPv6 over a card: [docs/network.md](docs/network.md) has the plan
- of `fallocate`: to take a piece out of a file or push one in, and disks as files
- extended attributes, of any kind and on any file system: every call refuses them with `EOPNOTSUPP`, and only `flistxattr` says "none" for a file without any. **`cp -a` and `tar` lose them.** Those on a disk from Linux stay as they are, but nobody sees them here, so a program whose rights are kept that way (`security.capability`) runs without them
- timers on processor time, real-time signals that queue, real-time policies and namespaces

## Checked

| Command | What it does |
|---|---|
| `test/boot.sh` | boots 18 machines, with 1 to 16 processors and up to 8 GiB; eleven die on purpose, two of them by running a data page, and three of those must start again |
| `test/programs.sh` | programs that work, programs that must be stopped for breaking a memory rule, both fuzzers, crowds of processes and threads on up to 16 processors, and output compared with Linux for a dozen programs, two of them shell scripts |
| `test/bench.sh`, `bench/boot.py`, `bench/churn.c` | times against Linux in the same machine: calls, boots, and threads that share a memory map |
| `test/crash.py` | cuts the power at every write of a run, see below. Needs root for loop mounts |
| `init=/disk -- stress 8 16 1`, with `DISK=` an ext4 image | 16 processes write, cut, rename and delete for 8 seconds, every byte compared, also after mounting again |
| `init=/names -- 25`, also with `ext4` and `DISK=` | 16 processes look names up while others rename, make and delete them |
| `test/tables.sh` | 44 partition tables, right and broken, compared with Linux; then random broken ones, where everything written to a partition must be found inside of it and nowhere else |
| `test/fuzzdisk.sh` | damaged ext4 disks, see below |
| `test/root.sh` | boots a shell from an ext4 disk without an archive, and from a partition of a GPT and of an MBR, changes its root and remounts, compared with Linux; the disk must be clean afterwards |
| `test/programs/holes.c`, on both kernels | every call that moves a program's bytes, with memory that ends in the middle: files, pipes, sockets, TCP and UDP, at the borders of pages, blocks and chunks, and 50 structures of other calls |
| `test/programs/harm.c`, on both kernels | what no program may be able to do: numbers and pointers out of all bounds, a loader at the end of all addresses, and races of `poll`, `sysinfo`, `/proc` and the routes with whoever changes what they look at; and long lists in `/proc/net` that must not keep a processor busy |
| `test/pressure.sh` | writes that stop half way, compared with Linux; then a control group with 20 MiB writes, reads, maps and changes a file of 60 MiB, in order and at random, beside one that must not lose anything, and pages are written to through a mapping until they are on the disk; every byte checked, also after mounting again, what must come out is in `test/expected` |
| `test/lost.sh` | a disk that refuses to write one block: `syncfs`, `sync_file_range` and `fsync` must each say so, once to everybody who has the file or the file system open, and what a failed write was promised is free again, compared with Linux |
| `test/busy.sh` | a disk that is made read-only while six programs change names and files on it, let go with a file still being written and mounted again at once, and mounted by two at the same time, compared with Linux and clean for `e2fsck`; and one that began as ext3 |
| `test/exchange.sh` | passes one disk back and forth between Linux and bernel, five kinds of ext4; each changes a good part of some 30,000 names and prints what it leaves, and the other must find the same |
| `init=/inet net=rough -- rough` | TCP over a line that loses 4% of the packets, doubles 4% and delays 10%, every byte checked |
| `init=/inet net=hostile -- hostile` | the same with an altered copy next to every packet: connections may break, the kernel may not |
| `test/wire.sh` | bernel and Linux on one cable, in every combination: datagrams, streams both ways, short connections, every byte checked. With `hostile`, bernel damages every frame it gets and must survive that |
| `test/dhcp.sh` | busybox on bernel gets an address by DHCP from Linux over a cable, then looks at it and changes it with `ip`, compared with Linux as the client |
| `test/netbench.sh` | sockets against Linux: [docs/climb-net.md](docs/climb-net.md) |
| `test/fsbench.sh` | what programs do with files, against Linux with ext4, XFS and `tmpfs`: [docs/climb-files.md](docs/climb-files.md) |
| `tools/run.sh threads=60 init=hello` | pipes, mutexes and timed sleep between many kernel threads, every byte checked |
| `tools/run.sh soak=300` with 16 processors | five minutes of contended locks, frames and timers; compares the clocks of the processors |
| `tools/run.sh fuzz=60 init=hello` | breaks program headers and hammers the memory calls against a model |

Every run counts frames, files, pipes and processes before and after, so a leak fails it. Long runs report how much time the host took from each processor.

The longest run so far, on 16 processors with 8 GiB: 150 seconds of contended locks and frames, 150 seconds of 144 kernel threads (1 TiB through pipes and 247 million mutex handovers, every byte and count right), then 192 programs with threads, with everything given back.

Not checked: real hardware, other loaders (Firecracker, Cloud Hypervisor), more than 16 processors.

**Power cuts.** QEMU logs every write and flush of a run whose steps each end in `fsync` or `syncfs`, while another process keeps the journal busy and, in every other run, one more calls `sync` all the time. For every write, `test/crash.py` builds the disk that a cut there would leave, and with `--torn` also ones where only some of the writes since the last flush arrived. `e2fsck` must have nothing to repair beyond replaying the journal and finishing deleted files, and Linux must read every synced byte. 4,892 cuts from five runs, 1,052 of them recovered by bernel itself: nothing lost, nothing damaged. The test is known to notice mistakes: it fails when a flush is left out, when `fsync` returns early, when `syncfs` doesn't wait for a file somebody else is writing, when a file gets its blocks before their data, when freed blocks are used too soon, and when the journal forgets what was freed.

**Damaged disks.** `test/fuzzdisk.sh` breaks disk images and lets programs work on them, in two ways: a few bytes to whole blocks at random, or with `AIM=1` one field of one structure, set to a value chosen to hurt and with every checksum made right again. In 3 million random disks it found six bugs, four crashes and two endless loops. The aimed kind found a seventh within 150 disks. All are fixed. Since then every number ext4 reads from a disk is checked where it is used, a block of records belongs to one owner, and no file gets the file system's own blocks; of 107,000 disks after that, most of them aimed, none failed. The sixth random one came up later on the kernel from before those checks, and had nothing to do with them. For 420 aimed disks `e2fsck` was asked before and after bernel used them. What it found afterwards followed from the damage that was there: a map that calls used blocks free still makes two files share them, which nobody can see without reading every file.

**Hours.** Two kinds of long run come before a push to the kernel, and both must be without a failure:

- *An hour of short guests*, each started anew, with 1 to 16 processors and 256 MiB to 2 GiB. They take turns: a minute of programs that fight for memory and swap, with every byte checked, then 40 seconds of races over names in `/proc`, control groups, folders and ended processes. This finds what goes wrong early and in a certain size. With the races in it since 89bbe31.
- *One guest that stays up*, for 20 minutes before a push and for 50 when a kernel goes into an image. Each round runs the same programs, compares their output with the first round's, and adds the races. This finds what only time shows: memory that isn't given back, clocks that drift, work that slows down. With the races in it since 89bbe31. On a8d2db6 the kernel's own memory stopped at 37 MB in round 27 and stayed there to round 44, the last.

Not done yet: an unbroken hour in one guest on a machine that isn't rented by the hour.

**Two in one place.** Where two programs can meet in a folder, each pair meets once and is then left alone, because the next change would repair what the meeting broke. Then what was made is counted against what is there, by listing and by name, before and after a new mount, and only then comes `e2fsck`. Any one of these alone misses faults: a folder with a wrong checksum still lists everything until the disk is mounted again.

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
| MiB on disk | | | 2.0 | 28.1, or 9.0 compressed | 16.3 compressed |

About 50 ms of every row are QEMU and its firmware. bernel's own part was 3 to 4 ms when it was last measured from inside, before ext4 came.

A boot is repeated when the host took more than 0.5% of its time. That is stricter for short boots, so bernel had 18 repeated, the small Linux 11 and Ubuntu 3. An earlier run without that rule gave the same picture.

Read these with care. bernel has far fewer drivers and features to set up, and no defenses against processor bugs yet. Its other processors join while the first program already runs; Linux waits for them. And a Linux tuned further than Firecracker's configuration would come closer. `bench/boot.py` makes these numbers, and [docs/climb.md](docs/climb.md) says how they came about.

## Against other kernels

[docs/numbers.md](docs/numbers.md) has every row against Ubuntu's Linux, a small one, Asterinas, Unikraft and gVisor, with the versions, the noise and the commands to repeat it. Files are in [docs/climb-files.md](docs/climb-files.md), sockets in [docs/climb-net.md](docs/climb-net.md).

bernel does less per call than Linux: no security modules, no tracing, and few defenses against processor bugs. Some of its lead will go as those arrive.

## Known gaps

**Don't use a kernel from `b569288` to `18b364c` with an ext4 disk.** On those, any program that may write to a file can stop the machine with one `write` whose memory ends, or for which the disk is full, right after a multiple of 64 pages.

**Up to `5b50f68` any program can stop the machine**, on purpose with one call (`rt_sigreturn` without a stack, `rt_sigqueueinfo` with a wild pointer, a made up loader), or by chance with `poll` on a pipe, a terminal or a socket that others use at the same moment.

**Up to `9bd7270` a disk can be damaged** by `mount -o remount,ro` while others make or remove names on it, and by mounting it again right after `umount -l` while a file on it was still written.

- ext4 refuses blocks of 1 and 2 KiB, encryption, inline data and the bitmap clusters of `bigalloc`. Files without extents (from ext2 and ext3) and disks with an unfinished orphan file can only be read.
- A disk has 15 partitions at most, more are left out. When a partition's length isn't a multiple of 4 KiB, its last few sectors can't be reached. On NVMe and SATA disks one that doesn't start at a multiple of 4 KiB is left out. Unlike Linux, bernel uses the table at the end of a disk when the first one of a GPT is broken.
- An indexed directory that grows while a program lists it may show a name twice or not at all.
- One lock covers all descriptors that wait in messages, and while the search for lost sockets runs, none can be sent or received. It gets at most one part in 32 of the time.
- On a processor without RDRAND, `getrandom` and `/dev/urandom` give numbers that can be guessed. The boot warns of it. Intel's have it since 2012 and AMD's since 2015, but a virtual machine may hide it.
- TCP has no timestamps, congestion control only as in RFC 5681, and no urgent data. A flood of half-open connections is only limited, without cookies.
- Over a card: IPv4 only, and no datagrams longer than a packet, in or out. On a virtio card, what was sent last keeps its memory until something else is sent or comes in.
- When a router says that packets are too long for the way, TCP sends shorter ones from then on, and a datagram that doesn't fit fails with `EMSGSIZE`. That is kept for ten minutes for each address, 64 at a time. Because of a datagram no way counts as narrower than 1,280 bytes, since such a message is easy to forge; on one that is, longer datagrams get lost. When a way loses long packets without a word, TCP notices after three silences in a row, one and a half seconds or more, and sends shorter ones on that connection; once they get through, a single long one shows whether it was only an outage. Datagrams aren't helped by that.
- The options for multicast, for the largest packet on a path, and for errors of a UDP socket are missing or do nothing.
- Netlink doesn't tell of changes by itself: groups are accepted, but nothing is sent to them. `SO_BINDTODEVICE` is kept and shown, but packets of other cards still arrive, and filters on packet sockets do nothing, so a program gets more than it asked for.
- A socket has no `SO_PEERPIDFD`, `SO_ATTACH_FILTER` or out-of-band bytes.
- Renames of folders, and from one folder to another, happen one at a time in the whole system.
- Each `tmpfs` has limits of its own, by default half of the memory and as many files as that has pages, and takes `size=`, `nr_blocks=`, `nr_inodes=`, `mode=`, `uid=` and `gid=`, also with `remount`. `huge=`, `mpol=` and `noswap` are accepted and do nothing. `ramfs` has no limits and is shown as `tmpfs`.

- A control group pays for its programs' own memory, cached files, `tmpfs`, page tables, stacks, descriptors and pipes, but not yet for packets that wait in sockets and for small objects of the kernel. `memory.high`, `memory.low`, `memory.min` and `memory.swap.max` are only remembered. `cpu.weight` and `cpu.max` go by ticks of 4 ms, so they are right over some tenths of a second. There is no `io` controller, and groups can't be frozen.
- Single rights, Linux's capabilities, belong to a process with all its threads and not to one thread, and files can't carry any.
- `/proc` has no counts of page faults, switches or input and output, and of the network only the lists of sockets.
- Few mitigations for processor bugs. Against Meltdown programs get page tables of their own, tested only by forcing that on processors without the bug. Nothing keeps one program's branches from misleading another's. `DESIGN.md` says what exists.
- Forgetting page tables waits for every processor of a program, also one the host has paused.
- Changing a program's memory map takes the whole map alone; only page faults share it.
- One lock covers the whole family of processes: `fork`, exit, `wait4` and sending signals.
- Shared anonymous memory is filled in whole at the first `fork`: 2.6 GiB of it take 6 to 7 seconds in a VM. Others run meanwhile.
- Small objects and thread stacks keep the memory they once took.
- Only root can activate swap. It takes a whole idle, unpartitioned virtio disk with a version 1 `SWAPSPACE2` header, 4 KiB pages, at most 2 GiB of usable space and no bad pages. Only zero flags are accepted. `swapoff` returns `EBUSY` while any slot is in use. Pages are stored unencrypted and may remain on disk after use.
- Reclaim runs in the faulting address space. It skips locked pages, files, shared pages and tables, and pages charged to a control group with a memory limit, its own or one above it, because `memory.swap.max` isn't enforced. A program can still run out of memory with free swap. When one that sleeps holds nearly all memory, others with many threads have to do with the little that is left and hardly get on. With 6 of 8 threads each in 128 MiB, the slowest thread did 3 rounds of a test in 30 seconds, and 166,000 on Linux, which puts the sleeper's pages away. `test/swap.sh` exercises this in disposable guests, including disk errors.
- `mlock` brings pages in, and a program's own stay, but pages of files can still go when memory is short. Future locked areas are filled on demand. `personality` is remembered, but changes nothing.
- On a processor without a deadline timer, timed sleep ends at the next tick, so up to 4 ms late.
- `fanotify` can't be asked for permission, and names files only by a descriptor, not by handle or name.
- Keys have no `/proc/keys`, no helper program that fetches a missing one, no lasting rings and no handing of a session to the parent. The ring a thread makes for its process is there for all its threads at once.
- Every change of what an `epoll` watches takes one lock for the whole system.
- A frame freed to a list never becomes part of a larger block again.
- The clock assumes a TSC that runs at one speed on all processors.
- With 16 processors on a 16-processor host, a tick can come up to about 30 ms late. The host's own count of the time it took explains most of those, not all.
- Console output waits for the serial port with the log locked and interrupts off, 64 bytes at a time.
- An NMI only stops a processor for a panic. Any other is a panic itself.

## Build and run

Needs Blood 0.0.30, clang, LLVM and lld 18, QEMU, and for the test programs `musl-gcc` and `cpio`.

    tools/build.sh && tools/archive.sh
    ARCHIVE=out/programs.cpio CPUS=4 tools/run.sh init=/hello
    test/boot.sh && test/programs.sh

To compare with Linux, put a kernel image at `out/vmlinuz`. To test blibc too, copy its `out/lib` to `out/blibc/lib` before `tools/archive.sh`.

On the command line: `quiet` prints less, `marks` shows where the boot's time went, `selftest` tests all processors first, `init=NAME` picks the program, ` -- ` at the end starts its arguments, `root=/dev/vda`, `root=/dev/vda1` or `root=PARTUUID=...` takes the root from a disk or a partition, read-only unless there is also `rw`, `runs=N` repeats it, `trace` logs every system call, `everywhere` runs it on every processor, `stay` keeps the machine up, and `die=` with `panic`, `overflow`, `bounds`, `null`, `text`, `data`, `direct`, `stack`, `early`, `twice`, `stuck` or `deaf` ends it that way. `settle` waits at the end until nothing is left and counts what was not given back. `write=` names the disks of a PC that may be written, and `defend=` and `meltdown=` choose the defenses, see [docs/metal.md](docs/metal.md).
