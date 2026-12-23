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
- **Raw access.** Blood can't check it, so it stays in few places: user memory only in `kernel/user.blood` and two loops in `arch/boot.S`, page tables of programs only through `page_slot`.
- **Kernel objects** *(planned)*. One slab cache per type and processor. An object is a small `Copy` struct around its address, with a function per field, so two processors never overwrite each other's fields through a copied struct.
- **Address spaces.** Areas say what may be where; pages come on first touch. Today that is a sorted array, at most 84 areas, for one processor. *(planned)* A tree with a lock per area, so page faults in different areas of one process run in parallel, and copy-on-write with a count per frame.
- **User memory.** Copies check the range, open SMAP for the copy only, and turn a fault that can't be served into `EFAULT`. A page without rights isn't present at all, so the kernel can't read it for the program either.

## Running things

- A processor runs one program from start to end. *(planned)* One run queue per processor, stealing when idle. Threads sleep on wait queues inside the object they wait for.
- `SYSCALL` enters on the program's kernel stack and builds the same frame as a trap, so signals will need one way to change it. The kernel uses no vector registers, so a system call doesn't save the program's.
- Locks hand over in order, and each waiter spins on a word of its own.

*(planned)*

- Lookups that happen on every call (files, processes, paths) read without a lock, and memory is reclaimed once every processor has passed a quiet point.
- No lock covers a whole subsystem on a path a benchmark can reach. Every lock has a rank, checked in test builds.
- `io_uring` is a first-class way in: the plain calls and the ring reach the same functions.

## Failure

Blood's checks (range, overflow, division) stay on in the kernel. One that fails stops all processors and prints the source line and the callers. Code that handles user input returns an error instead of relying on them.

## Layout for two owners

| Folder | Owner | Contents |
|---|---|---|
| `arch/`, `tools/` | shared | assembly, linker script, build |
| `kernel/` | first | boot, memory, processes, scheduling, signals, futexes |
| `io/` *(planned)* | second | devices, page cache, file systems, sockets, terminals |

They meet at three interfaces: the file object (read, write, poll, map, ioctl), the wait queue, and the frame allocator.
