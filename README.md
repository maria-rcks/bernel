<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bernel" height="56">
</picture>

A kernel that runs Linux programs, written in [Blood](https://blood-lang.org). Part of an experiment in building a Linux system from the bottom up.

It boots in a virtual machine, or [from a USB stick](docs/metal.md) on a PC with UEFI, which nobody has tried on real hardware yet. It uses all processors, has ext4, terminals, users and `/proc`, and runs many Linux programs unchanged, static ones and ones with shared libraries: a shell with pipes and background jobs, for example. Its network is young: virtio cards, IPv4, TCP and UDP. Programs that need a call it doesn't have fail, and the memory limit of a control group doesn't count cached files or what the kernel keeps yet. Early work: do not rely on it. [STATUS.md](STATUS.md) says what works and how to build it, [DESIGN.md](DESIGN.md) where it is going, and [docs/blood-without-an-os.md](docs/blood-without-an-os.md) what Blood needs to run on bare hardware.

## Against other kernels

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/numbers-dark.svg">
  <img src="docs/numbers-light.svg" alt="Start the machine: gVisor 42 ms, bernel 59 ms, Unikraft 166 ms, small Linux 284 ms, Asterinas 489 ms, Ubuntu 833 ms. Start a program: bernel 35 µs, small Linux 39 µs, Ubuntu 46 µs, Asterinas 100 µs, gVisor 355 µs. Fork a process: bernel 20 µs, small Linux 50 µs, Ubuntu 56 µs, Asterinas 93 µs, gVisor 207 µs. Start and join a thread: bernel 10 µs, small Linux 28 µs, Ubuntu 29 µs, gVisor 45 µs, Asterinas 59 µs, Unikraft 182 µs. Page fault: bernel 357 ns, small Linux 494 ns, Ubuntu 590 ns, gVisor 1.3 µs, Unikraft 1.4 µs, Asterinas 2.5 µs. One byte through a pipe: bernel 138 ns, small Linux 178 ns, Ubuntu 184 ns, Asterinas 384 ns, Unikraft 1.4 µs, gVisor 1.5 µs." width="760">
</picture>

Of 18 rows bernel is fastest in 13, level in 3 and behind in 2: Asterinas is ahead with 64 KiB through a pipe and with unmapping a page. Much of the lead over Linux comes from what bernel leaves out, such as most defenses against processor bugs. [All rows, the versions, what was left out and how to repeat it](docs/numbers.md).

## License

[MIT](LICENSE)
