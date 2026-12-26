<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bernel" height="56">
</picture>

A kernel that runs Linux programs, written in [Blood](https://blood-lang.org). It boots in a virtual machine, uses all processors, and has ext4, terminals, users and a young network.

Early work: do not rely on it. Programs that need a call it doesn't have fail.

## Benchmarks

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/numbers-dark.svg">
  <img src="docs/numbers-light.svg" alt="bernel c884537 vs Ubuntu Linux 7.0.0-44: Calls and boot 17 fastest, 2 level, 0 lost; Sockets 18 won, 2 lost; Files 87 won, 23 lost. Highlights: Start the machine 85 ms vs 1.05 s (12.3x), Fork with 64 MiB 18.3 µs vs 737 µs (40.3x), Start and join a thread 4.9 µs vs 29.3 µs (5.93x), Start a program 21.4 µs vs 61.2 µs (2.86x), TCP 1-byte round-trip 2.4 µs vs 18.7 µs (7.55x), Page fault 337 ns vs 478 ns (1.42x), ext4 stat 1 of 100k x8 1.8 µs vs 253 ns (0.13x, loss), Unix 128 KiB one-way x16 70.4 GB/s vs 95.7 GB/s (0.71x, loss)." width="760">
</picture>

Against Ubuntu Linux 7.0.0-44 on commit `c884537` (Dec 26, 2026, 8-vCPU AMD EPYC KVM): **17 fastest and 2 level of 19** calls & boot rows, **18 of 20** loopback socket rows won, and **87 of 110** ext4/tmpfs file rows won. bernel leaves out much that Linux does, most defenses against processor bugs, security modules, and tracing among it.

### Where bernel loses

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/losses-dark.svg">
  <img src="docs/losses-light.svg" alt="All 25 benchmark rows where bernel c884537 loses to Ubuntu Linux 7.0.0-44 (23 files, 2 sockets), sorted worst first from ext4 stat 1 of 100k x8 at 0.13x (1.8 µs vs 253 ns) and ext4 sequential cached read x1 at 0.42x (8.2 vs 17.0 GB/s) up to ext4 random 4K cold read x8 at 0.98x (9.1 vs 8.9 µs)." width="760">
</picture>

bernel trails Linux on 25 of 149 rows, mostly cached sequential reads, large directories, and multi-core `tmpfs` and socket throughput. The historic 6-kernel run against small Linux, Asterinas, Unikraft and gVisor (Dec 23, `aca24ee`) is preserved in [docs/numbers.md](docs/numbers.md).

[All numbers](docs/numbers.md) · [Files](docs/climb-files.md) · [Sockets](docs/climb-net.md)

## Build

[STATUS.md](STATUS.md) says how to build and start it.

[In detail](docs/guide.md) · [How it works](DESIGN.md) · [What works](STATUS.md)

## License

[MIT](LICENSE)
