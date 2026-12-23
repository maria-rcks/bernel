<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bernel" height="56">
</picture>

A kernel that runs Linux programs, written in [Blood](https://blood-lang.org). Part of an experiment in building a Linux system from the bottom up.

It boots in a virtual machine, or [from a USB stick](docs/metal.md) on a PC with UEFI, which nobody has tried on real hardware yet. It uses all processors, has ext4, terminals, users and `/proc`, and runs many Linux programs unchanged, static ones and ones with shared libraries: a shell with pipes and background jobs, for example. Its network is young: virtio cards, IPv4, TCP and UDP. Programs that need a call it doesn't have fail. Early work: do not rely on it. [STATUS.md](STATUS.md) says what works and how to build it, [DESIGN.md](DESIGN.md) where it is going, and [docs/blood-without-an-os.md](docs/blood-without-an-os.md) what Blood needs to run on bare hardware.

## Against other kernels

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/numbers-dark.svg">
  <img src="docs/numbers-light.svg" alt="Start the machine: gVisor 47 ms, bernel 57 ms, Unikraft 172 ms, small Linux 302 ms, Asterinas 506 ms, Ubuntu 872 ms. Start a program: bernel 36 µs, small Linux 42 µs, Ubuntu 61 µs, Asterinas 109 µs, gVisor 401 µs. Fork a process: bernel 24 µs, small Linux 33 µs, Ubuntu 58 µs, Asterinas 94 µs, gVisor 226 µs. Start and join a thread: bernel 11 µs, small Linux 22 µs, Ubuntu 30 µs, gVisor 51 µs, Asterinas 65 µs, Unikraft 223 µs. Page fault: bernel 391 ns, small Linux 518 ns, Ubuntu 619 ns, Unikraft 1.5 µs, gVisor 1.5 µs, Asterinas 2.7 µs. One byte through a pipe: bernel 157 ns, small Linux 188 ns, Ubuntu 194 ns, Asterinas 414 ns, Unikraft 1.4 µs, gVisor 1.6 µs." width="760">
</picture>

Of 18 rows bernel is fastest in 13 and level in 5. In two of those another one has the better middle: gVisor starts sooner, and the small Linux is a nanosecond ahead with `getppid`. bernel leaves out much that Linux does, most defenses against processor bugs among it, and gVisor runs with one layer of virtualization less than all others. [All rows, the versions, what was left out and how to repeat it](docs/numbers.md).

## License

[MIT](LICENSE)
