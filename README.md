<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/wordmark-dark.svg">
  <img src="logo/wordmark-light.svg" alt="bernel" height="56">
</picture>

A kernel that runs Linux programs, written in [Blood](https://blood-lang.org). Part of an experiment in building a Linux system from the bottom up.

It boots in a virtual machine on all processors and runs static Linux programs, among them a busybox shell with pipes, background jobs and signals. Files live in memory for now. Early work: do not rely on it. [STATUS.md](STATUS.md) says what works and how to build it, [DESIGN.md](DESIGN.md) where it is going, and [docs/blood-without-an-os.md](docs/blood-without-an-os.md) what Blood needs to run on bare hardware.

## License

[MIT](LICENSE)
