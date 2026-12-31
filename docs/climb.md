# The climb

What was tried to make bernel faster or smaller, and what came of it, so that nobody tries the same twice. Every kept change is a commit with its own numbers. Numbers are the middle of several runs, old and new in turn, on one quiet virtual machine of a fixed size (16 processors, 32 GiB, an AMD EPYC, nested KVM).

## Before trusting a number

A virtual machine shares its host. Of 14 fresh ones, 8 lost between 2% and 60% of their time to others when all processors were busy, and one that began quiet didn't stay so. That can slow some kernels more than others. bernel's first lead in `fork`, 2.3 times, was measured without looking, and came out as 1.3 and 1.8 on two quiet machines. So look for a quiet machine first, and let `bench/boot.py` and `test/bench.sh` repeat the boots the host disturbed. They go only by the time the host took, never by the result.

**Where the linker puts things matters.** The same source with only unrelated parts moved gives 56 or 64 ns for `clock_gettime`, and 211 or 243 for one byte through a pipe: 8 ns for each small copy to or from a program come and go. The alignment of the copy function isn't the reason, 0, 16 and 48 within a cache line were tried, and the cause isn't known. So in those rows a difference of that size says nothing, unless it stays when unrelated code moves too. Aligning all functions to 32 or 64 bytes, loops to 32, or all blocks nobody falls into to 32 didn't change any row by more than its range, so the build doesn't.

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

Later, with ext4, the network and more devices to look for, bernel's own part had grown to 3.7 ms (3.3 to 5.4) with 2 processors and 4 GiB. Half of that is asking the PCI bus, two trips to the host for each of some hundred reads, and most of the rest unpacking the archive.

| Change | Own part of the boot | Kept |
|---|---|---|
| read the PC's clock once and look again only at its seconds | 0.1 ms less | yes |
| look at the PCI bus in a thread beside the unpacking | 3.7 to 3.4 ms, with ranges that overlap: the other processors have hardly come by then | no: that is half a percent of the row, for one more thing that can go wrong at boot |

gVisor starts in 55 ms and bernel in 60, and about 55 of bernel's are over before its first instruction. gVisor has no machine to start. So this row can't be won by more than noise with this QEMU.

**What was learned.** In a virtual machine the first touch of a page costs about 13 µs where the host maps 4 KiB pages, which it must below 2 MiB. Higher up it maps 2 MiB at once. So the fastest boot touches little memory, and touches it close together. A `cpuid` costs a trip to the host as well, but only matters on paths taken often: it once made a signal ten times slower.

**Second set.** Shapes never looked at while tuning: 4 processors with 1 GiB 52 ms, 8 with 3 GiB 58 ms, 12 with 2 GiB 59 ms, against 276, 312 and 287 for the small Linux.

**What limits it now.** About 3 to 4 ms are inside bernel, most of that unpacking the archive into files. The other 50 to 60 ms pass before its first instruction, in QEMU and its firmware.

## Waking a thread

In a virtual machine, waking a processor that has nothing to do is a trip to the host and costs about 10 µs. A thread that asks another for something and waits for the answer doesn't need a second processor at all. So bernel watches whether a thread that wakes another sleeps right after, and if it did so the last times, leaves the woken one to this processor.

Nanoseconds, the middle of six boots each in turn, 2 processors, and the range:

| Row | Before | After |
|---|---|---|
| pipe, to a thread and back | 11,786 (11,595 to 12,571) | 1,603 (1,570 to 1,642) |
| `fork`, exit, wait | 33,333 (31,951 to 36,491) | 21,295 (19,936 to 26,862) |
| thread, start and join | 14,082 (13,710 to 14,961) | 10,967 (10,282 to 11,982) |

The other 12 rows overlap. With 16 processors, `test/netbench.sh`, two runs of two rounds each: a byte there and back through a socket takes 2.4 to 3.2 µs instead of 13.3 to 14.5, and with 16 pairs at once 160 to 215 ns instead of 660 to 1,970. One way through a Unix socket goes from 8.2 to 16.9 GB/s with one pair, in eight runs each.

| Step | What it did | Kept |
|---|---|---|
| guess, and correct a wrong guess at the next tick | the woken thread waited up to 4 ms when the other computed instead of sleeping | no |
| look after 0.2 ms whether the guess was right | a wrong guess costs 0.15 ms at worst with 2 or 4 processors. With one processor that wait even fell from 2.2 to 0.14 ms in the middle | yes |
| count every late sleep as a wrong guess | the timer itself made threads late, so `fork` lost its gain | no: only a guess that made somebody wait counts |
| don't guess for threads that wake others less often than every 0.2 ms | `fork` with 64 MiB had gone from 351 to 382 µs because of the extra timer, and is level again | yes |

## An idle processor looks before it halts

In a virtual machine halting is a trip to the host, and so is the interrupt that ends it. Many pauses are shorter than those two. So a processor whose last pauses took less than 200 µs on average watches its own list for as long before it halts, with interrupts on. While it does, nobody sends it an interrupt. Only on KVM.

2 processors, 7 boots of each in turn, the middle and the range, in ns.

| Row | Before | Looking alone | Looking, and no interrupt meanwhile |
|---|---|---|---|
| thread, start and join | 10,245 (9,550 to 10,994) | 9,973 (9,356 to 12,126) | 3,716 (3,392 to 5,351) |
| `fork`, exit, wait | 21,193 (19,834 to 22,271) | 39,820 (32,217 to 40,890) | 14,893 (14,588 to 15,271) |
| `vfork`, `exec`, exit, wait | 35,082 (31,069 to 37,983) | 50,385 (46,482 to 56,051) | 24,601 (23,277 to 28,267) |
| pipe, to a thread and back | 1,303 (1,260 to 1,320) | 1,299 (1,258 to 1,329) | 1,293 (1,256 to 1,332) |

Looking alone is a loss, because the interrupt then stops a processor that runs. So the two are one change. With 8 processors it is the same, and no other row moves. The start of the machine takes as long as before (149 and 151 ms, 31 boots each).

**A thread that sleeps, from the wake-up to its first instruction,** with pauses of 0 to 300 µs between the wake-ups, 4 processors (`sched two`): from 29.7 to 2.7 µs in the middle, and one in a hundred over 53 before and 34 now.

**Two wake-ups in a row** could find the same idle processor. It took the first, and when that stayed busy the second waited for a tick, though others had nothing to do: 24 of 400 with 4 processors and 111 of 400 with 16, also before this change. Now a second one goes to an idle processor for which nothing waits yet, and one that finds two threads in its list calls another. None of 400 is late. `test/programs/sched.c` fails without it.

**What it costs the host:** processor time of QEMU for 8 seconds with 4 processors, in seconds, the middle of three and for Linux one run. A timer every 150 µs already kept the host looking before.

| | Before | After | Linux |
|---|---|---|---|
| nothing to do | 0.78 | 0.67 | 1.42 |
| a timer every millisecond | 1.06 | 0.99 | 1.91 |
| a timer every 150 µs | 8.48 | 8.58 | 9.27 |
| a timer every 50 µs | 8.63 | 8.94 | 9.53 |

| Tried | What came of it | Kept |
|---|---|---|
| look at everybody's list, not only the own | took threads that were left with a processor on purpose: a byte there and back within one processor 10% slower | no |
| 8 or 30 pauses between two looks | nothing | no |
| leave a woken thread here only if the one that wakes sleeps within 2 or 4 µs, not 10 | nothing | no |

## Waking beside threads that compute

A sleeper that shares a processor with threads that compute waited for their turns, 4 ms each. A turn at once was allowed only every 8 ms. A program that wakes every 8.33 ms and is late once by 0.33 ms missed the next one, and waited 1 to 12 ms. Tracing one wake-up after another showed it: those at the front of the list ran after some 20 to 30 µs, all long waits were at its end.

Now each thread owes what it ran beyond its share, and one that owes less than two turns goes first when it wakes. [DESIGN.md](../DESIGN.md#running-things) has the rules.

`sched short`: twice as many busy threads as processors and one more, and one that sleeps 5 ms and works 0.5 ms. How often it was more than 6 ms late, of 600, three boots each in turn on two crowded cores of the host (load 46):

| | Before | After | Linux 6.12 |
|---|---|---|---|
| 1 processor | 130 | 19 | 40 |
| 2 processors | 282 | 8 | 54 |

With 2 processors the busiest thread got 3.8 to 6.2 times as much as the least, and now 1.2 to 1.4. Three busy threads, two that pass a byte back and forth, and one that forks, on 2 processors: 60 to 80 round trips a second before and 1,600 to 1,900 after, and forks from about 220 to 270. All work together, weighed by its length, is 2% less: there are four times as many switches.

| Step | What it did | Kept |
|---|---|---|
| charge the time on the clock | a host that stops the processor made a thread owe what it never ran, so it was late the next times | no: time the host took is left out, and two turns of debt are allowed for what the host doesn't tell |
| let early threads alternate every 0.2 ms | wake-ups were quick, but 2 ms of work was cut in pieces and frames were late | no: 3 ms, and only an interrupt's wake-up breaks in |
| a thread that owes too much waits behind all others | one that wants just about its share was 9 ms late now and then | no: only until it has earned the rest |
| start a new thread behind all others | half as many forks a second beside threads that wake often | no: it owes what its maker owes, who pays 1 ms for each |
| set the timer for each thread that a thread wakes | four times as many trips to the host, 6% less work | no: the next tick will do |
| at each tick take over a thread from a list that is longer by two | even shares for threads that never sleep | yes |

On 4 processors the cost is larger: five busy threads, a pair and one that forks got 5% less done in all (4 to 6% in three rounds), for 1,000 round trips a second instead of 360.

**The build of `bat` with a 120 Hz program beside it**, 4 processors, three rounds in turn: before that day's work (`62b180f`), before this change (`5f282b9`), with it and the next section's (`7a8a6fa`), and Linux 6.12. The host had a load of about 30 in the first round and 2 to 12 later.

| | `62b180f` | `5f282b9` | `7a8a6fa` | Linux |
|---|---|---|---|---|
| wake-up, middle, µs | 128, 141, 220 | 61, 95, 96 | 137, 68, 83 | 750, 583, 274 |
| wake-up, 1 in 100, ms | 14.0, 7.1, 8.5 | 0.9, 2.4, 4.1 | 23.1, 0.7, 0.8 | 49.5, 41.8, 70.2 |
| the latest, ms | 177, 100, 19 | 4.4, 27, 4.2 | 141, 2.1, 2.2 | 382, 122, 264 |
| late frames of 960 | 76, 55, 70 | 6, 16, 10 | 81, 0, 0 | 162, 102, 55 |
| build, s | 109.6, 110.9, 113.4 | 106.8, 105.4, 103.6 | 110.9, 104.7, 102.0 | 128.2, 120.2, 111.3 |

## A rest ends without setting the timer

An idle processor does without most of its ticks. When a thread came, the timer was set for the next one first, which in a virtual machine is a trip to the host. But a thread that is alone needs no tick. Now it starts at once, and the ticks come again when a second one waits there, or when the timer goes off, 48 ms later at most. Those left out count for whoever ran.

A thread wakes one on another processor, 4 boots each in turn on two crowded cores of the host, the lowest and highest boot. One in ten was faster than this after a pause of 20 ms: 87 to 99 µs before, 52 to 57 after. The middle after 1 ms: 69 to 98 before, 49 to 64 after. A quarter fewer trips to set the timer.

## Making other processors forget

When a mapping changes that threads on other processors may use, those must forget what they know of it before the page is used for something else. bernel sent each an interrupt, a trip to the host apiece, and waited. On 4 processors with five busy threads, a pair on pipes and one that forks, all in one process, 17% of all samples were in that wait.

KVM offers two things for it. One call interrupts many processors. And a processor that the host has paused can be marked, so it forgets everything before it goes on, and nobody waits for it. Five rounds in turn, the middle and the range:

| | before the wake-ups were changed (`5f282b9`) | before this | after |
|---|---|---|---|
| work done, weighed by its length | 60,400 (44,500 to 61,100) | 56,100 (53,200 to 57,800) | 60,100 (55,100 to 61,900) |
| forks a second | 381 | 356 | 437 |
| trips to the host in 8 s | 221,000 | 222,000 | 188,000 |
| wake-up, 1 in 100, ms | 5.2 | 4.0 | 3.9 |

So this wins back what the wake-ups had cost. That those cost trips to the host was a guess, and wrong: there were about as many before and after them. Leaving a woken thread on the processor of one that is about to sleep, also when busy threads wait there, changed nothing and isn't kept.

A build of `bat` at a host load of 15 to 20 took 132.0 and 131.4 s before, and 131.6, 122.4 and 127.4 s after.

### Not tested yet: a paused processor on real hardware

That a paused processor really forgets isn't shown. The machine this was measured on is itself a virtual machine, and there a fault planted on purpose goes unnoticed: a kernel that skips paused processors without marking them passes every test. Most likely the outer host empties the translations whenever it switches, so nothing old is left to find. What is known is that KVM did what was asked: it emptied translations 26,245 times in a run with the marks and 2,637 times in one without.

A test that means something needs:

- **KVM on bare metal**, not in a virtual machine, once with an Intel and once with an AMD processor. `cat /sys/module/kvm_*/parameters/ept` or `npt` must say that it uses nested page tables, and `systemd-detect-virt` must say `none`.
- **A host with fewer processors than the guest**, so that some are always paused: 8 or 16 for the guest on 2 of the host's, with `taskset`, and something else that keeps those two busy.
- **The planted fault first.** In `host_forgets` (`kernel/apic.blood`) return `was & PAUSED != 0` and leave the mark out. `test/programs/threads.c` checks a page that changes hands while other threads read it, and must see an old page with this kernel. If it doesn't within an hour, the machine can't show the fault, and a pass of the real kernel says nothing.
- **Then the real kernel**, for at least ten times as long as the planted one took to fail, also with swapping.
- **A look at the host's counters** (`query-stats` over QMP): `tlb_flush` must grow with the marks, or the host didn't offer them.

## Fresh memory, and swapping

In a virtual machine the first touch of a page is a trip to the host. Where the host has no large pages free, that is one for every 4 KiB, and a program that fills much memory waits for each. While one takes fresh memory fast, processors without a thread now touch and clear what comes next, up to 8 MiB ahead. They stop for any thread, and when memory runs short.

A program that swaps waited for each 128 KiB. Now up to 1 MiB goes at once, as several requests side by side, also for one that reads backwards.

A program writes 640 MiB and reads them again, with 512 MiB of memory, 4 processors, a swap disk in the host's memory, and guest memory the host backs with 4 KiB pages. Seconds for both passes, three rounds in turn:

| before | after | Linux 6.12 |
|---|---|---|
| 10.2, 11.4, 9.9 | 5.1, 4.7, 4.5 | 13.2, 14.4, 15.2 |

Trips to the host for the first touch are as many as before, 128,000, but split among four processors. Requests for the disk went from 626 waits to 88 for each pass over 80 MiB. With large pages on the host the first touch is quick anyway, and nothing changes. The published probe, 2,304 MiB in 2 GiB, can't be timed on this host: it is short of memory itself and takes the guest's back during the run.

## The end of an interrupt

Telling the interrupt controller that an interrupt is over is a trip to the host as well. KVM offers a word in memory instead, in which it says that it needn't hear of it. No row of the kernel's own benchmark moves. Over a network card, 16 boots each in turn, the middle and the range:

| | Before | After | Linux |
|---|---|---|---|
| a byte there and back | 38.1 µs (33.5 to 47.6) | 31.3 µs (25.5 to 36.8) | 33.3 µs |
| the same with 4 connections | 10.7 µs (9.7 to 11.3) | 9.0 µs (8.2 to 10.8) | 10.0 µs |

## Fences

Where one processor writes a word and then looks at another's, it needs a fence in between. LLVM makes `mfence` of that. On this processor that takes about 30 ns, and any instruction with `lock` takes a fourth of it and orders ordinary memory just as well. `mfence` was in every wake-up, every change of a program's memory and every pipe.

Nanoseconds, the middle of three boots each in turn on a busy machine, so only the steps count. The last line is the first and the last kernel on a quiet one, six boots each.

| Step | One byte through a pipe | `mmap` and `munmap` of a page | Kept |
|---|---|---|---|
| start | 311 (306 to 312) | 325 (324 to 377) | |
| `lock or` on the stack instead of `mfence` | 232 (226 to 232) | 227 (210 to 262) | yes |
| no fence for a wake-up right after a mutex was let go, which is a fence itself | 211 (202 to 222) | | yes |
| a program with one thread uses its descriptors without a lock or a reference: nobody else can close them | 168 (167 to 187) | | yes |
| copy up to 64 bytes to and from programs with plain moves instead of `rep movsb` | 278 to 282 | | no: nothing to win |
| **all kept ones, on a quiet machine** | **253 to 148** | **240 to 199** | |

## Signals

A handler starts with its registers and a description of the signal on the program's stack. bernel wrote and read those word by word, about 48 small copies to and from the program for each signal. Now it puts them together in the kernel and copies the block once. `rt_sigprocmask` also made the thread look for signals each time, and now does so only when one waits. A signal to itself: 813 (810 to 828) to 605 ns (586 to 608), four boots each in turn, and the other 14 rows overlap.

## Frames given and taken

| Change | Row | Before | After | Kept |
|---|---|---|---|---|
| don't clear a pipe's pages before they are written | 64 KiB through a pipe | 2,194 (2,166 to 2,310) | 1,810 (1,765 to 1,861) | yes |
| unmapping turns interrupts off once for 32 pages, not for each | unmapping a touched page | 12 (12 to 13) | 10 (10 to 11) | yes |
| unmapping goes along the entries of a page table instead of walking all levels for each page, twice | the same | 11 (10 to 11) | 7.0 (6.9 to 8.3) | yes |
| 32 pages are linked and handed over as a whole batch | the same | 7.0 (6.9 to 8.3) | 7.0 (6.9 to 7.2) | no |
| the first page of a batch lists the other 31, so nothing is written to those | the same | 7.2 (7.0 to 8.0) | 4.2 (4.2 to 4.4) | yes |
| a pipe's pages stay with it until it closes | 64 KiB through a pipe | 1,905 (1,883 to 1,975) | 1,888 (1,797 to 2,178) | no |
| copying 8 bytes at a time instead of one (`rep movsq`) | the same | 1,905 (1,883 to 1,975) | 2,193 (1,976 to 2,918) | no |
| a large write borrows 16 frames in a row, so it is one copy instead of 16 | the same | 1,853 (1,814 to 1,890) | 1,466 (1,453 to 1,592) | yes |

## The clock

A program asked the kernel for the time with a system call. Now each has a page that reads the processor's counter itself. `clock_gettime` of the C library: 64.3 (63.8 to 65.4) to 19.2 ns (19.1 to 19.6), eight boots each in turn. The kernel's clock multiplies by a factor now instead of dividing twice: the system call went from 65.8 (65.2 to 66.7) to 59.5 ns (58.8 to 63.1), and a byte to another thread and back from 1,338 (1,321 to 1,346) to 1,273 (1,257 to 1,287). The other rows overlap in a longer run of fourteen boots each.

Most of the 19 ns is the fence before the counter is read: without it, it would be 8.8. But then the processor may read the counter before the program has seen what comes first, and a thread that has seen another's time can get an earlier one. `bench/rivals.py` checks that now. Asterinas' clock went back in all of eight boots, in one of them in 291,643 of a million reads.

## Descriptors

A process could have 512. It can have 1,048,576 now, and `fork`, `execve` and exit only look as far as the highest one that was used. `fork`, exit and wait: 23.7 (22.2 to 26.0) to 21.7 µs (21.3 to 23.2), six boots each in turn. All rows overlap.

## A fork of much memory

`fork` copied each entry of the page tables and counted each page once more, though most children soon end or start another program. Now parent and child share the last level's table wherever private memory without a file fills all 2 MiB of it, and only who changes something there gets a copy. With 64 MiB, `fork`, exit and wait went from 361 (354 to 374) to 23 µs (22 to 30), three boots each in turn; the other rows overlap.

Is that work only put off? The same fork, and then, in microseconds, two boots each:

| | Before | After | Ubuntu's Linux |
|---|---|---|---|
| the parent writes one page in each 2 MiB | 398, 451 | 239, 226 | 843 |
| the parent writes every page | 14,309, 14,620 | 14,286, 14,026 | 25,402 |
| the child writes every page | 14,053, 14,155 | 14,017, 13,933 | 23,128 |
| the child unmaps all of it | 435, 431 | 292, 285 | 1,017 |

## Threads that share a memory map

`bench/churn.c`, thousands a second, 8 processors, middle of five or six boots each, in turn, on one machine that lost about 1% of its time or less. The ranges are wide here, often a third up and down, so only large differences count. Against the small Linux of `bench/boot.py`: 35 for mapping, touching and unmapping a page with 8 threads, 106 without touching, 1820 page faults.

| Change | What it did with 8 threads | Kept |
|---|---|---|
| page faults share the map, and only changes to it are exclusive | page faults 327 to 2272, unmapping 64 pages at a time 5 to 13. **The price:** map, touch, unmap 91 to 60, and without touching 946 to 786 | yes: it wins far more than it costs, and all rows stay ahead of Linux |
| tell all processors to forget at once and wait then, only the pages in question, and once per unmap instead of per 512 pages | no clear difference in any row | yes, as a fix: the old code looked for other processors before it changed the tables, not after |
| look again for some microseconds before going to sleep on a mutex | on a busy host map and unmap without touching went from 142 to 430 with 2 threads, on a quiet one nothing changed; touched pages got slower, 77 to 42 | no |
| a fault that has to wait for the map does its work while it has it alone | page faults 2732 to 491: each such fault makes the next ones wait as well | no |

**What limits it now.** Unmapping a touched page interrupts every other processor that runs the program, on Linux too. The way out would be to unmap without holding the map during that wait, with the address kept back until all have answered.
