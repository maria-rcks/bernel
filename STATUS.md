# Status

**Static Linux programs run, one per processor.** Next: processes, up to a busybox shell.

## Works

- PVH boot under QEMU with KVM and with plain emulation, on all processors
- memory map, frame allocator, page tables with 4 KiB, 2 MiB and 1 GiB pages, write or execute but never both
- exceptions, a 250 Hz timer on every processor, and a panic that names the source line and the callers
- queued spin locks
- static programs, fixed or position independent, built with musl or glibc, from the archive the loader passes
- areas, demand paging, `mmap`, `munmap`, `mprotect` and `brk` for private and anonymous memory
- about 30 system calls, enough for the C library to start and print

## Not there yet

No second process, no threads, signals, files, or input. An exception ends the program instead of raising a signal. `MAP_SHARED` memory is private, since nobody can share it yet. `CLOCK_REALTIME` counts from boot.

## Checked

| Command | What it does |
|---|---|
| `test/boot.sh` | boots 15 machines, with 1 to 16 processors and up to 8 GiB; eight die on purpose, two of them by running a data page |
| `test/programs.sh` | programs that work, programs that must be stopped for breaking a memory rule, both fuzzers, 1,760 runs on 16 processors, and output compared with Linux |
| `test/bench.sh` | times against Linux in the same machine |
| `tools/run.sh soak=300` with 16 processors | five minutes of contended locks, frames and timers; compares the clocks of the processors |
| `tools/run.sh fuzz=60 init=hello` | breaks program headers and hammers the memory calls against a model |

The fuzzers count frames before and after, so a leak fails the run.

Not checked: real hardware, other loaders (Firecracker, Cloud Hypervisor), more than 16 processors.

## Known gaps

- A space holds 84 areas, and one processor.
- A frame freed to a list never becomes part of a larger block again.
- The clock assumes a TSC that runs at one speed on all processors.
- Console output waits for the serial port with the log locked and interrupts off.
- An NMI only stops a processor for a panic. Any other is a panic itself.

## Build and run

Needs Blood 0.0.19, clang, LLVM and lld 18, QEMU, and for the test programs `musl-gcc` and `cpio`.

    tools/build.sh && tools/archive.sh
    ARCHIVE=out/programs.cpio CPUS=4 tools/run.sh init=/hello
    test/boot.sh && test/programs.sh

To compare with Linux, put a kernel image at `out/vmlinuz`.

On the command line: `init=NAME` picks the program, `runs=N` repeats it, `everywhere` runs it on every processor, `stay` keeps the machine up, and `die=` with `panic`, `overflow`, `bounds`, `null`, `text`, `data`, `direct` or `stack` ends it that way.
