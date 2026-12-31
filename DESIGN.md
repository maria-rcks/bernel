# Design

bernel runs unmodified x86-64 Linux programs: same system call numbers, structures, signals and ELF rules. Inside, nothing follows Linux. It is written from the manuals, the interface headers and what programs observably do, never from Linux's source.

Sections marked *(planned)* are decisions without code yet.

## Boot

A PVH loader (`qemu -kernel`) enters `arch/boot.S` in 32-bit mode. That sets up temporary tables, enters the high half and calls `bn_main` in Blood, which reads the memory map, builds the real page tables, and moves to a stack with an unmapped gap under it. `bn_run` starts the interrupt controller, the clock and the other processors.

| Address | Contents |
|---|---|
| `0xffff800000000000` | all RAM, in the largest pages that fit |
| `0xffffc90000000000` | kernel stacks, 16 KiB each, with a gap under each |
| `0xffffc98000000000` | device registers |
| `0xffffffff80000000` | the kernel image; no page is both writable and executable |

## Memory

- **Frames.** Boot leaves free memory untouched. A processor allocates from its own list and takes the shared lock once per 32 frames.
- **Fresh memory ahead.** While a program takes memory nobody has used yet fast, processors without a thread touch and clear the next runs, up to 8 MiB. In a virtual machine that is a trip to the host for each page. They give way to any thread.
- **Raw access.** Blood can't check it, so it stays in few places: user memory only in `kernel/user.blood` and two loops in `arch/boot.S`, page tables of programs only through `page_slot`.
- **Kernel objects.** One list of free ones per type and processor. Their frames stay with the type: what a busy hour needed is not given back. An object is a small `Copy` struct around its address, with a function per field, so two processors never overwrite each other's fields through a copied struct.
- **Address spaces.** Areas say what may be where; pages come on first touch. The areas are in a tree under one mutex, which is never held while a file is asked for a page. A file knows who maps it. *(planned)* A lock per area, so page faults in different areas of one process run in parallel.
- **User memory.** Copies check the range, open SMAP for the copy only, and turn a fault that can't be served into `EFAULT`. A page without rights isn't present at all, so the kernel can't read it for the program either.

- **The clock page.** One frame that every program sees above its stack and none can write to: a small shared library with `clock_gettime`, `gettimeofday` and `time`, and the three numbers they need. The kernel's own clock does the same sums with the same numbers, so both ways to ask agree to the nanosecond. A new time of day is a single word, so there is nothing to retry.
- **Control groups.** The table that counts a frame's owners also says which group pays for it, so a page that several processes share is paid once, by whoever got it first, and given back to the right group by whoever frees it last. A processor pays for 32 pages at a time. A group without room first drops pages of files nobody used lately, takes them from programs that have them mapped, and has changed ones written; only when that doesn't help is its largest process ended. The top group pays for nothing, so a program outside of any other group costs what it did without them. Who is in which group changes under the family lock, and `cgroup.kill` and `fork` take the same lock, so nobody is born past it.

## Running things

- Each processor has its own list of ready threads and takes from another's when it is empty. The kernel isn't preempted: a thread gives way when it sleeps, when it leaves the kernel after its time is up, or when a long loop asks.
- **Who goes first.** Threads take turns of a tick, 4 ms. Each owes what it ran beyond its share, and earns an `n`th of the time it doesn't run while `n` others want the processor. One that wakes and owes less than two turns goes ahead of those that wait, and the running one gives way on its next way out of the kernel: at once for a wake-up from an interrupt, after 0.2 ms for one from a thread. One that owes more waits until it has earned it. So nobody gets more than a share by sleeping often, and those that wait for a turn get one at least every 20 ms. What the host takes from a processor counts for nobody, as far as it says so. A new thread owes what its maker does.
- At each tick a busy processor looks at one other, and takes a thread over if two more wait there.
- Threads sleep on wait queues inside the object they wait for. A file operation never waits for another program; it says `EAGAIN`, and one place does the waiting for blocking calls, `poll` and rings alike. [docs/interface.md](docs/interface.md) has the rules.
- **Shares.** Only while some control group hands down the `cpu` controller, the next thread is the one whose group is behind, by a time that goes slower with more weight, and each processor also looks at the list of one other. A group over its quota rests on the way back to the program, where a thread holds nothing others wait for.
- What to run or call is a number and a `match`, never a function pointer.
- `SYSCALL` enters on the thread's kernel stack and builds the same frame as a trap, so signals need only one way to change it. The kernel uses no vector registers, so a system call doesn't save the program's.
- Locks hand over in order, and each waiter spins on a word of its own.

- Lookups that happen on every call (files, processes, paths) read without a lock, and memory is reclaimed once every processor has passed a quiet point.
- No lock covers a whole subsystem on a path a benchmark can reach. Every lock has a rank, checked in test builds.
- `io_uring` is a first-class way in: the plain calls and the ring reach the same functions.

## Files

**ext4**, because Debian's images use it, `e2fsck` and Linux can check every disk we write, and its format is documented well enough to write without looking at Linux. It is read and written in full except for its rarest features.

- **Pages.** Every file is a tree of pages, found without a lock. A page nobody uses is marked dead before it goes, so a finder that comes late looks again. Memory that a lock-free reader may still see is freed only after every processor has given way (`retire`).
- **Names** are cached, also those that don't exist. A cached path is walked without a lock and without writing to shared memory. Every rename changes a count, and a walk that saw it change starts over. A walk that has to sleep takes references first.
- **Writing.** A write only touches pages and promises itself room. Later the data goes to free blocks, and only when it is there do the blocks and the new size enter the file. So the journal never refers to data that isn't on the disk, and no old bytes of other files can show up after a power cut.
- **The journal** saves all changes of a while as one transaction: copy the touched blocks, write the copies, flush, write the commit block, flush. Only copies are ever written to their real places, and later. Blocks that were freed are used again only when the transaction that freed them is safe.
- **What a disk says is never trusted**, whatever its checksum: every number is checked where it is used, and a contradiction makes the file system read-only.

Sources: opened while writing this were Linux's interface headers for virtio, the man pages' structures as the C library's headers have them, and FreeBSD's `sys/fs/ext2fs` (BSD): its headers, checksum and hash files. The directory hash is a translation of the last, with its notices kept. PCI, virtio's behavior, ext4's extents and index, and the journal's format were written from general knowledge of those published formats, without a document at hand, and settled by what QEMU, `e2fsck` and Linux accept. No source of Linux, e2fsprogs or other copyleft code was opened.

## Processor bugs

The places are in the entry code and in `switch_to`. As with SMAP, each is written as no-ops that boot replaces on processors that need it, so others pay nothing. Four defenses exist, in `metal/defend.blood` and `metal/isolate.blood`: page tables of their own for programs, a fence after the entry's `swapgs`, clearing the processor's buffers on the way out, and the one switch that newer processors have to keep a program's branch history away from the kernel. The rest of the table is *(planned)*.

With tables of its own a program sees two pages of the kernel's code, the interrupt table, and six pages for each processor, none with secrets in it. [docs/interface.md](docs/interface.md#programs-apart-from-the-kernel) has the rules. Every entry then forgets the processor's memory of tables. Numbers for tables (PCID) would avoid that; the code is there behind the option `numbered`, but no machine to test it on, so it is off.

| Where | What | Against |
|---|---|---|
| `after_entry` | a barrier after `swapgs`; clearing or untraining branch history on processors that need it | Spectre v1 on entry, branch history injection, Retbleed, SRSO |
| every index or size from a program | force it to 0 past the limit, without a branch, after the check | Spectre v1 |
| the whole kernel | no indirect calls by design; no jump tables from the compiler either | Spectre v2 |
| `switch_to`, between processes | a branch prediction barrier and a filled return stack | Spectre v2 between programs |
| `before_exit` | clear the processor's buffers | MDS and its relatives |
| a second set of entry points, chosen at boot | run programs on tables without the kernel | Meltdown, on Intel processors that have it |

The return instruction stays the hard part: Retbleed and SRSO need work at every entry on the AMD processors these tests run on. The Linux column in every comparison shows both with and without its defenses.

## Failure

Blood's checks (range, overflow, division) stay on in the kernel. One that fails stops all processors and prints the source line and the callers. A watchdog does the same for a processor that is stuck, even with interrupts off. Code that handles user input returns an error instead of relying on them.

## Layout for two owners

| Folder | Owner | Contents |
|---|---|---|
| `arch/`, `tools/` | shared | assembly, linker script, build |
| `kernel/` | first | boot, memory, processes, scheduling, signals, futexes |
| `io/` | second | file kinds, devices, page cache, file systems, sockets, terminals |

They meet at the file object, the wait queue and the frame allocator: [docs/interface.md](docs/interface.md).
