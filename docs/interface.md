# The interface between processes and files

For whoever writes `io/`: devices, file systems, sockets, terminals. `kernel/` is boot, memory, processes, scheduling, signals and pipes. Both are one Blood package, `bernel`, and may call every `pub fn` of the other, but only what is on this page is kept stable.

## An open file

`kernel/file.blood`. A file is its address. `file_new(kind, data, flags)` makes one with a single reference, `file_keep` and `file_drop` count, and the last drop calls `kind_close`. `data` is yours: the address of your own object, or a number.

A kind is a number in `io/kinds.blood` with an arm in each function there it needs:

| Function | Promise |
|---|---|
| `kind_read(f, mut b, at)` | fills `b` with `buf_put`, returns how many bytes; 0 is the end |
| `kind_write(f, mut b, at)` | takes from `b` with `buf_get`, returns how many bytes |
| `kind_queue(f, write)` | the wait queue to watch after `EAGAIN` |
| `kind_poll(f)` | which of `IN`, `OUT`, `ERR`, `HUP` hold now |
| `kind_has_position`, `kind_size` | for files with a place to read from; others get `at == HERE` |
| `kind_close(f)` | free `data`, not the file |

**An operation never waits for another program or the network.** If there is nothing to read or no room, it fails with `EAGAIN` and changes nothing. `file_read` and `file_write` do the waiting, so blocking calls, `poll`, `epoll` and `io_uring` share one path. Waiting for a disk or a mutex inside an operation is fine.

`Buf` may be user or kernel memory. Use only `buf_put`, `buf_get` and `b.left`; it will become a list of pieces. Both can fault, sleep and fail with `EFAULT`, so never call them with a spin lock held.

A `match`, not a function pointer, picks the kind: the compiler checks it, and the kernel makes no indirect calls.

## Waiting

`kernel/wait.blood`. A queue is `QUEUE_SIZE` zeroed bytes in the object waited for. Waiting is always these steps, in this order:

    wait_add(queue, thread_waiter(), IN | EXCLUSIVE, this_thread())
    sleep_prepare()
    look again: is the wait over?  yes: sleep_cancel()  no: wait_sleep(thread_waiter(), time)
    wait_remove(thread_waiter()), and from the top if there is more to wait for

The other side changes the condition first and then calls `wake(queue, events, most)`. It may do so in an interrupt. An `EXCLUSIVE` waiter that was picked but leaves without using it must `wake` the next. Wake only after an operation that moved something: a waiter that found nothing is in the queue itself.

`mutex_lock` is for anything that may sleep while holding it. The object must outlive `mutex_unlock`, not just the time it is held: count its users separately.

## Locks and interrupts

- `lock` for spin locks no interrupt handler takes, `lock_irq` for those one does. Never sleep, fault or allocate with one held.
- Take them in this order: yours, then a wait queue, then the scheduler's. The log's comes last.
- Interrupts at vectors `VECTOR_IO` to 239 arrive in `io_interrupt`, which may only note things and `wake`.
- The kernel isn't preempted. A loop that can run for a millisecond calls `give_way()`. After 8 seconds the watchdog stops the kernel and says where.

## Memory

- `object_new(kind)` and `object_free` for objects up to 2048 bytes, zeroed. Your kinds run from `K_IO` to `KINDS`; say their size in `io_object_size`.
- `frame_try()` for a zeroed 4 KiB frame, `frame_free` to return it. It is at `DIRECT + frame`. `frames_run(n)` for frames in a row, meant for device rings at start.
- User memory only through `Buf` or `kernel/user.blood`. Keep raw reads and writes in small functions named after the field.
- A size or offset from a program can be any number, and an overflow stops the kernel: check before adding.

## Where the kernel calls you

`io_start` (first thread, before any program), `io_thread` (threads you start with `thread_new(RUN_IO + n, arg)` and `thread_start`), `io_interrupt`, `io_fired`, `io_object_size`.

## Who does what

`io/` takes `openat` and everything with a path, `lseek`, `stat`, directories, mounts, `ioctl`, terminals, `epoll`, sockets, and later `io_uring`. Its system calls go in `io/calls.blood` as `io_call(frame, nr)`, which `kernel/syscall.blood` asks for every number it doesn't know. `kernel/` keeps descriptors (`fd_file`, `fd_new`, `fd_swap`), `mmap`, `execve` and `poll`.

Two agents share `io/`:

| Processes and terminals | Files and network |
|---|---|
| `terminal`: consoles, line editing, job control, pseudoterminals | paths, mounts, `chroot`, `pivot_root`, the root on a disk |
| `epoll`, with `eventfd`, `timerfd` and `signalfd` | file systems and disks, `inotify` |
| `proc`: `/proc` | sockets, Unix ones too, TCP/IP, `virtio-net` |
| kinds 32 to 47 | kinds 16 to 31, and 48 and up |

**Settled since**

- A frame has a count of owners. `frame_share` adds one, `frame_free` gives one up, `frame_mine` says whether the caller is the only one. One with several may be mapped by programs: never reuse it for something else.
- `kind_page(f, index)`, yours: the page cache's frame for a page of the file, with a share for the caller; `ENXIO` past the end. `kind_page_written(f, index)` comes before the first write through a shared mapping.
- `path_open(name, flags, mode)`, yours, for `execve`.
- `io/place.blood`, yours: one word per process for its root, working directory and `umask`. User ids are `R_UID`, `R_EUID`, `R_GID`, `R_EGID` in the process.
- `signal_waits()` is true when a wait should end; fail with `RESTART`, and the call starts again or becomes `EINTR`, as the handler wants. `group_signal(group, sig)` is for terminals. Call it from a thread.
- `kind_waits(f)` says whether a file has queues. `poll` and `epoll` use it with `kind_queue` and `kind_poll`, and need nothing more. `epoll` keeps its places in the queues until the file closes, so a queue must live as long as `kind_close` hasn't been called. It may call `kind_poll` from any process.
- `C_GAVE_WAY` is set only in `schedule` and by ticks from user mode or an idle processor.

`test/programs.sh` must pass, and `threads=SECONDS` on the command line stresses all of this.

## Real machines

`metal/` is for PCs: the boot program, the screen, keyboards, ACPI, interrupts, and drivers for real disks and network cards. It belongs to a third owner. What it asks of the rest:

- **An address in the image isn't at a fixed place in memory.** The boot program loads the kernel where the firmware has room. `image_pa(va)` gives the physical address; don't subtract `KBASE`.
- `metal_first`, `metal_mapped` and `metal_cpu_start` are called where they stand in `main` and `cpu_start`. Under PVH the first has nothing to do, so a virtual machine pays for a few comparisons.
- `put_byte` also writes to the screen, if there is one. The screen understands the escape sequences of a plain terminal (`TERM=linux`). `metal(M_SCREEN_AT)` is 0 without one.
- Keys arrive as bytes, the way a serial terminal would send them. `console_typed(b)` in `io/terminal.blood` takes one. Call it only in an interrupt on the first processor: the serial port does the same, and no two calls may overlap. It only keeps the byte. `metal/` knows nothing of line editing or signals.
- A real disk is a disk like any other, with a `K_DRIVER` that isn't 0. `request_send` checks the request and hands it to `metal_send(disk, r)`, which may sleep while the disk's queue is full; `request_finished` ends it, in an interrupt or with interrupts off. `K_FRAMES` is the most frames a request may move, because some disks take less than 64.
- **A real disk is only read** (`DISK_READ_ONLY`) unless the kernel's options name it: `write=` and its whole serial number, without spaces. The drivers check that again for every command.
- `vector_owner` may name something of `metal/`: `metal_owns(owner)` says so, and `metal_interrupt(owner)` serves it.
- **Network cards** *(a first form, to be settled with the network)*. `card_at(n)` is card `n` or 0. `card_send(card, frame, len)` gives a frame with one packet to the card, which frees it when it is gone; false means no room, and the frame is still yours. `card_take(card)` is the next packet as `(frame, len)`, and the frame is yours. `card_queue(card)` is a wait queue that wakes with `IN` for packets, room and cable. `card_address` and `card_link` say the rest. One pair of rings per card so far, no checksums and no joining or cutting of packets by the card; say what you need first.
- Names of `metal/` globals start with `M_`; they are in a page of their own, `k_metal`.

## Programs apart from the kernel

On processors with Meltdown a program can read whatever its page tables map, also the kernel's half. There each address space gets a second top-level table for the time a program runs. Its lower half is the same as the first one's. Its upper half shows only what the first and last instructions in the kernel need: the entry code, the interrupt table, and of each processor its block, its four trap stacks and one entry stack. Other processors keep one table and the code they have now.

What that asks of `kernel/`:

- **Entry and exit** (`arch/boot.S`): the vectors, `trap_entry`, `k_syscall` and the ways out are in pages of their own, `k_entry` to `k_entry_end`. Seven no-ops of 7 bytes become jumps where the tables must be switched, as with SMAP. No Blood code runs on a program's tables.
- **`space_new`, `space_enter`, `space_drop` and `page_slot`** know the second table. `page_slot` copies a new top-level entry to it, which happens once per 512 GiB.
- **Never call `invlpg` or reload `cr3` directly for user memory.** `tlb_page(va)` and `tlb_all()` do it, and note that the program's side has to forget as well.
- **Nothing secret in a processor's block** (`C_...`), because programs could read it there: no data of programs, no keys. Addresses are fine.
- `TSS.rsp0` stays on the entry stack there, so `switch_to` doesn't set it.
- A trap that can come at any moment (NMI and its like) finds the kernel's tables in the second last word of its stack. That word must be there before the processor counts as live.
- A kernel page added to the upper half after boot needs nothing. A *top-level* entry added there does; all of them exist before the first program, as today.

`defend=all` forces it on any processor, for tests. `meltdown=defend` forces only this. A processor that needs it doesn't run programs without it, unless the options say `meltdown=allow`. `test=isolate` counts what programs see of the kernel, and what of that is wrong.

