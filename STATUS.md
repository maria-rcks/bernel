# Status

**Step 1, boot: done.** Next is step 2: processes, up to a busybox shell. No Linux program runs yet.

## Works

- PVH boot under QEMU with KVM and with plain emulation
- memory map, frame allocator, page tables with 4 KiB, 2 MiB and 1 GiB pages, write or execute but never both
- exceptions, with separate stacks for double fault, NMI and machine check
- a 250 Hz timer on every processor, by TSC deadline or periodic APIC timer; x2APIC or the older one
- all processors, found through ACPI (16 tested)
- a panic that stops the other processors and prints the cause, source line, registers and callers by name

## Checked

`test/boot.sh` boots 12 machines at once and checks what they print; `test/boot.sh tcg` does it without KVM. Six of them die on purpose: a panic, an overflow, an index out of range, a null write, a write to code, and a stack overflow. Every normal boot also has all processors contend for one lock and trade frames, looking for one given out twice.

Not checked: real hardware, other loaders (Firecracker, Cloud Hypervisor), more than 16 processors, more than 5 GiB, running for longer than a second, and that data pages refuse to execute.

## Known gaps

- Lock words are test-and-set: unfair, and slow with many processors. To replace before step 2 leans on them.
- A frame freed to a list never becomes part of a larger block again.
- Processors start one after another.
- An NMI that lands between a user entry and `swapgs` would use the wrong `%gs`. There is no user mode yet; fix it with the first one.
- The clock assumes a TSC that runs at one speed on all processors.

## Build and run

Needs Blood 0.0.19, clang, LLVM and lld 18, QEMU.

    tools/build.sh
    CPUS=4 MEM=1G tools/run.sh
    test/boot.sh

`tools/run.sh stay` keeps the machine up after its checks; `die=panic`, `die=overflow`, `die=bounds`, `die=null`, `die=text` and `die=stack` end it in that way.
