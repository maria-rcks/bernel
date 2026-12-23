# The climb

What was tried to make bernel faster or smaller, and what came of it, so that nobody tries the same twice. Every kept change is a commit with its own numbers. Numbers are the middle of several runs, old and new in turn, on one quiet virtual machine of a fixed size (16 processors, 32 GiB, an AMD EPYC, nested KVM).

## Before trusting a number

A virtual machine shares its host. Of 14 fresh ones, 8 lost between 2% and 60% of their time to others when all processors were busy, and one that began quiet didn't stay so. That can slow some kernels more than others. bernel's first lead in `fork`, 2.3 times, was measured without looking, and came out as 1.3 and 1.8 on two quiet machines. So look for a quiet machine first, and let `bench/boot.py` and `test/bench.sh` repeat the boots the host disturbed. They go only by the time the host took, never by the result.

**Where the linker puts things matters.** The same source with only unrelated parts moved gives 56 or 64 ns for `clock_gettime`, and 211 or 243 for one byte through a pipe: 8 ns for each small copy to or from a program come and go. The alignment of the copy function isn't the reason, 0, 16 and 48 within a cache line were tried, and the cause isn't known. So in those rows a difference of that size says nothing, unless it stays when unrelated code moves too.

## Boot time

`bench/boot.py` starts the clock right before QEMU and reads the serial port, so firmware and loading count for everyone. `marks` on bernel's command line shows the time inside, step by step.

**Noise.** Two runs of four boots each without a change differ by up to 9 ms for bernel, 50 ms for the small Linux and 76 ms for Ubuntu's. Differences below that are only believed from the marks, which differ by about 0.3 ms.

**Starting point**, milliseconds to the first program: 220 with 2 processors and 512 MiB, 328 with 16 and 8 GiB.

| Change | 2 processors, 512 MiB | 16 processors, 8 GiB | Kept |
|---|---|---|---|
| run the self-test only when asked | 217 to 111 | 328 to 144 | yes |
| print less with `quiet`, 16 bytes per look at the serial port | 111 to 105 | 144 to 124 | yes |
| take the clock's rate from KVM instead of measuring it | 105 to 69 | 124 to 89 | yes |
| start all processors at once and don't wait for them | 75 to 60 | 99 to 73 | yes |
| ask `cpuid` each question only once during the boot | 66 to 66 | 87 to 85 | no: nothing to win, those calls weren't the cost |
| take memory behind the kernel first, not at 1 MiB (inside bernel) | 7.4 to 2.8 | 10.0 to 5.3 | yes |
| clear a frame's owner count when it is first used, not all at boot (inside bernel) | 3.2 to 2.9 | 5.5 to 3.9 | yes |

**What was learned.** In a virtual machine the first touch of a page costs about 13 µs where the host maps 4 KiB pages, which it must below 2 MiB. Higher up it maps 2 MiB at once. So the fastest boot touches little memory, and touches it close together. A `cpuid` costs a trip to the host as well, but only matters on paths taken often: it once made a signal ten times slower.

**Second set.** Shapes never looked at while tuning: 4 processors with 1 GiB 52 ms, 8 with 3 GiB 58 ms, 12 with 2 GiB 59 ms, against 276, 312 and 287 for the small Linux.

**What limits it now.** About 3 to 4 ms are inside bernel, most of that unpacking the archive into files. The other 50 to 60 ms pass before its first instruction, in QEMU and its firmware.

## Threads that share a memory map

`bench/churn.c`, thousands a second, 8 processors, middle of five or six boots each, in turn, on one machine that lost about 1% of its time or less. The ranges are wide here, often a third up and down, so only large differences count. Against the small Linux of `bench/boot.py`: 35 for mapping, touching and unmapping a page with 8 threads, 106 without touching, 1820 page faults.

| Change | What it did with 8 threads | Kept |
|---|---|---|
| page faults share the map, and only changes to it are exclusive | page faults 327 to 2272, unmapping 64 pages at a time 5 to 13. **The price:** map, touch, unmap 91 to 60, and without touching 946 to 786 | yes: it wins far more than it costs, and all rows stay ahead of Linux |
| tell all processors to forget at once and wait then, only the pages in question, and once per unmap instead of per 512 pages | no clear difference in any row | yes, as a fix: the old code looked for other processors before it changed the tables, not after |
| look again for some microseconds before going to sleep on a mutex | on a busy host map and unmap without touching went from 142 to 430 with 2 threads, on a quiet one nothing changed; touched pages got slower, 77 to 42 | no |
| a fault that has to wait for the map does its work while it has it alone | page faults 2732 to 491: each such fault makes the next ones wait as well | no |

**What limits it now.** Unmapping a touched page interrupts every other processor that runs the program, on Linux too. The way out would be to unmap without holding the map during that wait, with the address kept back until all have answered.
