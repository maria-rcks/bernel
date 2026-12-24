<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bernel" height="56">
</picture>

A kernel that runs Linux programs, written in [Blood](https://blood-lang.org). It boots in a virtual machine, uses all processors, and has ext4, terminals, users and a young network.

Early work: do not rely on it. Programs that need a call it doesn't have fail.

## How much faster

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/numbers-dark.svg">
  <img src="docs/numbers-light.svg" alt="Start the machine: gVisor 46 ms, bernel 62 ms, Unikraft 173 ms, small Linux 293 ms, Asterinas 501 ms, Ubuntu 840 ms. Start a program: bernel 37 µs, small Linux 42 µs, Ubuntu 52 µs, Asterinas 109 µs, gVisor 416 µs. Fork a process: bernel 23 µs, small Linux 34 µs, Ubuntu 43 µs, Asterinas 94 µs, gVisor 232 µs. Start and join a thread: bernel 11 µs, small Linux 22 µs, Ubuntu 30 µs, gVisor 53 µs, Asterinas 65 µs, Unikraft 201 µs. Page fault: bernel 401 ns, small Linux 520 ns, Ubuntu 594 ns, Unikraft 1.5 µs, gVisor 1.6 µs, Asterinas 2.6 µs. One byte through a pipe: bernel 155 ns, small Linux 188 ns, Ubuntu 193 ns, Asterinas 420 ns, Unikraft 1.5 µs, gVisor 1.6 µs." width="760">
</picture>

Fastest in 12 of 19 rows, level in 7. bernel leaves out much that Linux does, most defenses against processor bugs among it. [All numbers](docs/numbers.md)

## Build

[STATUS.md](STATUS.md) says how to build and start it.

[In detail](docs/guide.md) · [How it works](DESIGN.md) · [What works](STATUS.md)

## License

[MIT](LICENSE)
