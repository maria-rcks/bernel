# Status

**Static Linux programs run as processes, many per processor.** Next: `fork`, `execve`, signals and futexes, up to a busybox shell.

## Works

- PVH boot under QEMU with KVM and with plain emulation, on all processors
- memory map, frame allocator, page tables with 4 KiB, 2 MiB and 1 GiB pages, write or execute but never both
- exceptions, a 250 Hz timer on every processor, and a panic that names the source line and the callers
- queued spin locks, sleeping mutexes, wait queues, timed sleep
- threads on every processor, with stealing and time slices for programs
- descriptors, pipes, and read-only files from the archive the loader passes
- a watchdog for stuck processors
- static programs, fixed or position independent, built with musl, glibc or [blibc](https://github.com/maria-rcks/blibc), from that archive
- areas, demand paging, `mmap`, `munmap`, `mprotect` and `brk` for private and anonymous memory
- about 45 system calls

## Not there yet

No `fork` or `execve`, no threads in programs, signals, writable files, or input. An exception ends the program instead of raising a signal. `MAP_SHARED` memory is private, since nobody can share it yet. `CLOCK_REALTIME` counts from boot.

## Checked

| Command | What it does |
|---|---|
| `test/boot.sh` | boots 15 machines, with 1 to 16 processors and up to 8 GiB; eight die on purpose, two of them by running a data page |
| `test/programs.sh` | programs that work, programs that must be stopped for breaking a memory rule, both fuzzers, 1,760 runs on 16 processors, and output compared with Linux |
| `test/bench.sh` | times against Linux in the same machine |
| `tools/run.sh threads=60 init=hello` | pipes, mutexes and timed sleep between many kernel threads, every byte checked |
| `tools/run.sh soak=300` with 16 processors | five minutes of contended locks, frames and timers; compares the clocks of the processors |
| `tools/run.sh fuzz=60 init=hello` | breaks program headers and hammers the memory calls against a model |

Every run counts frames, files, pipes and processes before and after, so a leak fails it. Long runs report how much time the host took from each processor.

Not checked: real hardware, other loaders (Firecracker, Cloud Hypervisor), more than 16 processors.

## Against Linux

Nanoseconds each, the same static program in the same virtual machine (2 processors, 1 GiB, nested KVM on an AMD EPYC), five boots each in turn, December 23, 2026. Linux is Ubuntu's 7.0.0-44.

| | bernel | Linux | Linux, `mitigations=off` |
|---|---|---|---|
| `getppid` | 86 | 172 | 142 |
| `clock_gettime` as a system call | 200 | 240 | 242 |
| a call that doesn't exist | 89 | 156 | 125 |
| `mmap` and `munmap` of a page | 425 | 2027 | 2041 |
| the same, touching the page | 1524 | 4593 | 4595 |
| page fault, 4 KiB | 1184 | 1696 | 1708 |
| unmapping a touched page | 183 | 190 | 188 |

Read these with care. These were taken before there was a scheduler. bernel does far less per call: no signals to look for, no accounting, no memory limits, and no mitigations for processor bugs. Some of the lead will go as those arrive. Programs also normally read the clock without a system call on Linux, and bernel can't do that yet.

## Known gaps

- No mitigations for processor bugs such as Spectre and Meltdown.
- A lock's queue stops while the host has paused the processor that is next in it. Interrupts still arrive. KVM has a call to wake that processor, not used yet.
- A space holds 84 areas and one thread. A process has 512 descriptors.
- Small objects and thread stacks keep the memory they once took.
- Timed sleep ends at the next tick, so up to 4 ms late.
- A frame freed to a list never becomes part of a larger block again.
- The clock assumes a TSC that runs at one speed on all processors.
- In the five-minute run one processor of 16 went 424 ms without a tick, once. The cause isn't known; the host pausing it is the likely one.
- Console output waits for the serial port with the log locked and interrupts off.
- An NMI only stops a processor for a panic. Any other is a panic itself.

## Build and run

Needs Blood 0.0.19, clang, LLVM and lld 18, QEMU, and for the test programs `musl-gcc` and `cpio`.

    tools/build.sh && tools/archive.sh
    ARCHIVE=out/programs.cpio CPUS=4 tools/run.sh init=/hello
    test/boot.sh && test/programs.sh

To compare with Linux, put a kernel image at `out/vmlinuz`. To test blibc too, copy its `out/lib` to `out/blibc/lib` before `tools/archive.sh`.

On the command line: `init=NAME` picks the program, `runs=N` repeats it, `everywhere` runs it on every processor, `stay` keeps the machine up, and `die=` with `panic`, `overflow`, `bounds`, `null`, `text`, `data`, `direct` or `stack` ends it that way.
