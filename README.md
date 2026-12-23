<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bernel" height="56">
</picture>

A kernel that runs Linux programs, written in [Blood](https://blood-lang.org). Part of an experiment in building a Linux system from the bottom up.

It boots in a virtual machine, or [from a USB stick](docs/metal.md) on a PC with UEFI, which nobody has tried on real hardware yet. It uses all processors, has ext4, terminals, users and `/proc`, and runs many Linux programs unchanged, static ones and ones with shared libraries: a shell with pipes and background jobs, for example. Its network is young: virtio cards, IPv4, TCP and UDP. Programs that need a call it doesn't have fail. Early work: do not rely on it. [STATUS.md](STATUS.md) says what works and how to build it, [DESIGN.md](DESIGN.md) where it is going, and [docs/blood-without-an-os.md](docs/blood-without-an-os.md) what Blood needs to run on bare hardware.

## Against other kernels

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/numbers-dark.svg">
  <img src="docs/numbers-light.svg" alt="Start the machine: gVisor 40 ms, bernel 56 ms, Unikraft 167 ms, small Linux 274 ms, Asterinas 482 ms, Ubuntu 809 ms. Start a program: bernel 38 µs, small Linux 54 µs, Ubuntu 63 µs, Asterinas 116 µs, gVisor 409 µs. Fork a process: bernel 21 µs, Ubuntu 47 µs, small Linux 53 µs, Asterinas 96 µs, gVisor 230 µs. Start and join a thread: bernel 11 µs, Ubuntu 22 µs, small Linux 29 µs, gVisor 52 µs, Asterinas 62 µs, Unikraft 191 µs. Page fault: bernel 373 ns, small Linux 517 ns, Ubuntu 600 ns, Unikraft 1.5 µs, gVisor 1.5 µs, Asterinas 2.7 µs. One byte through a pipe: bernel 142 ns, small Linux 184 ns, Ubuntu 189 ns, Asterinas 405 ns, Unikraft 1.4 µs, gVisor 1.6 µs." width="760">
</picture>

Of 18 rows bernel is fastest in 11, level in 3 and behind in 4: gVisor starts sooner and forks 64 MiB faster, and Asterinas is ahead with 64 KiB through a pipe and with unmapping a page. Much of the lead over Linux comes from what bernel leaves out, such as most defenses against processor bugs. [All rows, the versions, what was left out and how to repeat it](docs/numbers.md).

## License

[MIT](LICENSE)
