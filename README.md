<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bernel" height="56">
</picture>

A kernel that runs Linux programs, written in [Blood](https://blood-lang.org). Part of an experiment in building a Linux system from the bottom up.

It boots in a virtual machine, or [from a USB stick](docs/metal.md) on a PC with UEFI, which nobody has tried on real hardware yet. It uses all processors and runs static Linux programs, among them a busybox shell with pipes, background jobs and signals. Files live in memory for now. Early work: do not rely on it. [STATUS.md](STATUS.md) says what works and how to build it, [DESIGN.md](DESIGN.md) where it is going, and [docs/blood-without-an-os.md](docs/blood-without-an-os.md) what Blood needs to run on bare hardware.

## Against Linux

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/numbers-dark.svg">
  <img src="docs/numbers-light.svg" alt="Start a program: 32 µs, Linux 48. Fork a process: 24, Linux 33. Start and join a thread: 11, Linux 25. Map and unmap memory: 0.18, Linux 0.70. Page fault: 0.29, Linux 0.52. One byte through a pipe: 0.20, Linux 0.16." width="760">
</picture>

The same program in the same virtual machine, middle of nine boots. bernel still does less per call than Linux: no accounting, no limits, no mitigations for processor bugs. Part of the lead will go as those arrive. [All 15 rows](STATUS.md#against-linux).

## License

[MIT](LICENSE)
