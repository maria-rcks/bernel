<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bernel" height="56">
</picture>

A kernel that runs Linux programs, written in [Blood](https://blood-lang.org). Part of an experiment in building a Linux system from the bottom up.

It boots in a virtual machine, or [from a USB stick](docs/metal.md) on a PC with UEFI, which nobody has tried on real hardware yet. It uses all processors, has ext4, terminals, users and `/proc`, and runs many Linux programs unchanged, static ones and ones with shared libraries: a shell with pipes and background jobs, for example. Its network is young: virtio cards, IPv4, TCP and UDP. Programs that need a call it doesn't have fail. Early work: do not rely on it. [STATUS.md](STATUS.md) says what works and how to build it, [DESIGN.md](DESIGN.md) where it is going, and [docs/blood-without-an-os.md](docs/blood-without-an-os.md) what Blood needs to run on bare hardware.

## Against other kernels

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/numbers-dark.svg">
  <img src="docs/numbers-light.svg" alt="Start the machine: gVisor 46 ms, bernel 62 ms, Unikraft 173 ms, small Linux 293 ms, Asterinas 501 ms, Ubuntu 840 ms. Start a program: bernel 37 µs, small Linux 42 µs, Ubuntu 52 µs, Asterinas 109 µs, gVisor 416 µs. Fork a process: bernel 23 µs, small Linux 34 µs, Ubuntu 43 µs, Asterinas 94 µs, gVisor 232 µs. Start and join a thread: bernel 11 µs, small Linux 22 µs, Ubuntu 30 µs, gVisor 53 µs, Asterinas 65 µs, Unikraft 201 µs. Page fault: bernel 401 ns, small Linux 520 ns, Ubuntu 594 ns, Unikraft 1.5 µs, gVisor 1.6 µs, Asterinas 2.6 µs. One byte through a pipe: bernel 155 ns, small Linux 188 ns, Ubuntu 193 ns, Asterinas 420 ns, Unikraft 1.5 µs, gVisor 1.6 µs." width="760">
</picture>

Of 19 rows bernel is fastest in 12 and level in 7. In two of those another one has the better middle: gVisor starts sooner, and the small Linux is two nanoseconds ahead with a call that doesn't exist. bernel leaves out much that Linux does, most defenses against processor bugs among it, and gVisor runs with one layer of virtualization less than all others. [All rows, the versions, what was left out and how to repeat it](docs/numbers.md).

## License

[MIT](LICENSE)
