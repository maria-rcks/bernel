# The network against Linux

How fast sockets are within one machine, and what was tried. `test/netbench.sh` makes the tables. Both kernels run the same static program in the same virtual machine, booted in turn, Linux with its defenses against processor bugs on. A row's ratio is taken round by round and is the median of those, so it needn't be the quotient of the two medians next to it. bernel lacks most of those defenses yet, and will lose some of its lead with them.

## December 23, 2026: the first complete table

16 processors, 4 GiB, nested KVM on an AMD EPYC, Linux 7.0, seven rounds of 0.2 s a row. The host took 0.6 s of processor time in the whole run.

| | pairs | bernel | Linux | times as fast |
|---|---|---|---|---|
| Unix, a byte there and back | 1 | 14,170 ns | 18,430 ns | 1.34 (1.13 to 1.40) |
| TCP, the same | 1 | 14,700 ns | 25,150 ns | 1.63 (1.14 to 1.85) |
| UDP, the same | 1 | 13,840 ns | 23,230 ns | 1.64 (1.12 to 1.84) |
| UDP, 100 bytes to itself | 1 | 283 ns | 1,105 ns | 3.81 (3.68 to 4.06) |
| Unix datagram, the same | 1 | 323 ns | 511 ns | 1.59 (1.38 to 1.69) |
| Unix, one way, 128 KiB a call | 1 | 8,710 MB/s | 7,368 MB/s | 1.15 (0.76 to 1.69) |
| TCP, the same | 1 | 9,204 MB/s | 4,787 MB/s | 2.05 (1.24 to 4.10) |
| Unix, one way, 1 KiB a call | 1 | 1,609 MB/s | 893 MB/s | 1.71 (0.69 to 3.94) |
| TCP, the same | 1 | 651 MB/s | 242 MB/s | 2.71 (1.87 to 5.21) |
| TCP, join, a byte each way, close | 1 | 20,480 ns | 38,520 ns | 1.92 (1.65 to 2.02) |
| Unix, a byte there and back | 16 | 388 ns | 424 ns | 1.08 (0.30 to 2.16) |
| TCP, the same | 16 | 1,336 ns | 451 ns | **0.32** (0.28 to 1.07) |
| UDP, the same | 16 | 1,511 ns | 381 ns | **0.25** (0.23 to 1.25) |
| UDP, 100 bytes to itself | 16 | 20.8 ns | 129 ns | 5.88 (5.11 to 8.15) |
| Unix datagram, the same | 16 | 23 ns | 38.1 ns | 1.65 (1.51 to 1.89) |
| Unix, one way, 128 KiB a call | 16 | 71 GB/s | 158 GB/s | **0.43** (0.24 to 0.49) |
| TCP, the same | 16 | 63 GB/s | 117 GB/s | **0.50** (0.30 to 0.60) |
| Unix, one way, 1 KiB a call | 16 | 15.4 GB/s | 8.8 GB/s | 1.78 (1.54 to 2.08) |
| TCP, the same | 16 | 10.4 GB/s | 11.1 GB/s | **0.96** (0.80 to 1.09) |
| TCP, join, a byte each way, close | 16 | 1,673 ns | 5,421 ns | 3.43 (2.42 to 3.74) |

15 rows won, 5 lost, all of those with 16 pairs.

- **There and back with 16 pairs has two speeds.** In some boots both sides of a pair share a processor, in others each byte wakes another one, which costs an exit from the virtual machine. Linux mostly finds the first.
- **Bulk with 16 pairs** spends its time copying. The next thing to try is to give a socket's frames back to who sends on it while they are still in a cache.

## Over a card: first numbers

The same day, one guest with 4 processors and a Linux process on its host, over a virtio card with `vhost`, which computes checksums and cuts and joins packets. Four boots each in turn, a second a row, the middle of them and the range. `test/programs/wire.c` makes the rows; the setup needs root on the host and isn't in the repository.

| | bernel | Linux |
|---|---|---|
| TCP, a byte there and back | **49 µs** (46 to 54) | 38 µs (33 to 40) |
| TCP out of the guest, 128 KiB a call | **2.1 GB/s** (1.9 to 2.5) | 6.0 GB/s (4.8 to 6.8) |
| TCP into the guest | **5.7 GB/s** (5.5 to 6.0) | 6.6 GB/s (6.4 to 11.5) |

All three are lost. What the design asks for isn't there yet: packets are taken in by a thread and not on the way out of the kernel, and there is one pair of queues for all processors.

## What changed the numbers

| Change | Row | Before | After |
|---|---|---|---|
| Free frames change hands in batches, without walking along them under the lock | TCP, one way, 128 KiB, 16 pairs | 5.4 GB/s | 44 GB/s |
| | Unix, the same | 28 GB/s | 71 GB/s |
| Small objects do the same | Unix, one way, 1 KiB, 16 pairs | 4.2 GB/s | 15 GB/s |
| | TCP, the same | 4.5 GB/s | 9.2 GB/s |
| Ports are given in turn, and one that is only resting is used again at once within the machine | TCP, join, 16 pairs | 219 µs, and `connect` failed | 1.8 µs |
| No interrupts for packets that were sent. They are let go of at the next send | a byte there and back, over a card | 65 µs | 49 µs |
| | out of the guest | 1.1 GB/s | 2.1 GB/s |
| | into the guest | 3.9 GB/s | 5.7 GB/s |

The first two were read off single runs under `tools/profile.py`, which slows everything a little, the third off `test/netbench.sh`.
