# bernel in detail

A kernel that runs Linux programs, written in [Blood](https://blood-lang.org). Part of an experiment in building a Linux system from the bottom up.

It boots in a virtual machine, or [from a USB stick](metal.md) on a PC with UEFI, which nobody has tried on real hardware yet. It uses all processors, has ext4, terminals, users and `/proc`, and runs many Linux programs unchanged, static ones and ones with shared libraries: a shell with pipes and background jobs, for example. Its network is young: virtio cards, IPv4, TCP and UDP. Programs that need a call it doesn't have fail. Early work: do not rely on it. [STATUS.md](../STATUS.md) says what works and how to build it, [DESIGN.md](../DESIGN.md) where it is going, and [docs/blood-without-an-os.md](blood-without-an-os.md) what Blood needs to run on bare hardware.

## Against other kernels

Of 19 rows bernel is fastest in 12 and level in 7. In two of those another one has the better middle: gVisor starts sooner, and the small Linux is two nanoseconds ahead with a call that doesn't exist. bernel leaves out much that Linux does, most defenses against processor bugs among it, and gVisor runs with one layer of virtualization less than all others. [All rows, the versions, what was left out and how to repeat it](numbers.md).
