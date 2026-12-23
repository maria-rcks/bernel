<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bernel" height="56">
</picture>

A kernel that runs Linux programs, written in [Blood](https://blood-lang.org). Part of an experiment in building a Linux system from the bottom up.

It boots in a virtual machine, or [from a USB stick](docs/metal.md) on a PC with UEFI, which nobody has tried on real hardware yet. It uses all processors, has ext4, terminals, users and `/proc`, and runs many Linux programs unchanged, static ones and ones with shared libraries: a shell with pipes and background jobs, for example. Its network is young: virtio cards, IPv4, TCP and UDP. Programs that need a call it doesn't have fail. Early work: do not rely on it. [STATUS.md](STATUS.md) says what works and how to build it, [DESIGN.md](DESIGN.md) where it is going, and [docs/blood-without-an-os.md](docs/blood-without-an-os.md) what Blood needs to run on bare hardware.

## Against other kernels

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/numbers-dark.svg">
  <img src="docs/numbers-light.svg" alt="Start the machine: gVisor 55 ms, bernel 60 ms, Unikraft 175 ms, small Linux 318 ms, Asterinas 523 ms, Ubuntu 928 ms. Start a program: bernel 35 µs, small Linux 45 µs, Ubuntu 65 µs, Asterinas 135 µs, gVisor 403 µs. Fork a process: bernel 23 µs, small Linux 36 µs, Ubuntu 63 µs, Asterinas 108 µs, gVisor 227 µs. Start and join a thread: bernel 11 µs, small Linux 25 µs, Ubuntu 32 µs, gVisor 54 µs, Asterinas 76 µs, Unikraft 220 µs. Page fault: bernel 399 ns, small Linux 586 ns, Ubuntu 640 ns, gVisor 1.6 µs, Unikraft 1.7 µs, Asterinas 2.9 µs. One byte through a pipe: bernel 152 ns, Ubuntu 200 ns, small Linux 206 ns, Asterinas 441 ns, Unikraft 1.6 µs, gVisor 1.7 µs." width="760">
</picture>

Of 18 rows bernel is fastest in 11 and level in 7. In three of those another one has the better middle: gVisor starts sooner, and Asterinas is ahead with 64 KiB through a pipe and with unmapping a page. bernel leaves out much that Linux does, most defenses against processor bugs among it, and gVisor runs with one layer of virtualization less than all others. [All rows, the versions, what was left out and how to repeat it](docs/numbers.md).

## License

[MIT](LICENSE)
