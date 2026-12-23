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

## Over a card

One guest with 4 processors and a Linux process on its host, over a virtio card with four pairs of queues and `vhost`, which computes checksums and cuts and joins packets. Nine boots each in turn, half a second a row, the middle of them and the range, December 23, 2026. `test/programs/wire.c` makes the rows; the setup needs root on the host and isn't in the repository.

| | connections | bernel | Linux | bernel before |
|---|---|---|---|---|
| TCP, a byte there and back | 1 | 32.6 µs (29.7 to 36.6) | 32.6 µs (31.1 to 35.1) | 46.6 µs |
| TCP out of the guest, 64 KiB a call | 1 | **4.8 GB/s** (4.6 to 7.2) | 5.6 GB/s (4.5 to 6.9) | 4.9 GB/s |
| TCP into the guest | 1 | 8.2 GB/s (7.1 to 8.8) | 7.4 GB/s (6.9 to 8.3) | 6.8 GB/s |
| TCP, a byte there and back | 4 | **8.8 µs** (8.2 to 9.4) | 8.5 µs (7.9 to 10.0) | 18.9 µs |
| TCP out of the guest | 4 | **17.3 GB/s** (15.8 to 19.0) | 18.3 GB/s (10.7 to 22.4) | 5.4 GB/s |
| TCP into the guest | 4 | **20.6 GB/s** (16.2 to 23.9) | 21.4 GB/s (20.1 to 23.6) | 6.9 GB/s |

"Before" is the kernel of the same day with one pair of queues and a thread. Four rows are still lost, all but the second by less than the noise.

What did it was found by counting the exits of the virtual machine for each exchange, with the counters of KVM on the host: bernel took 7.0, Linux 3.7. Now it's 2.1.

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
| Packets of a connection go to the card in order, and only a confirmation with news about ranges counts as the sign of a loss | out of the guest | 2.1 GB/s | 4.5 GB/s |
| An idle processor looks for work for up to 200 µs before it halts, if its last pauses were shorter than that, and nobody sends it an interrupt meanwhile. Halts per exchange: from 2.0 to 0.03 | a byte there and back, over a card, 4 connections | 15.6 µs | 11.7 µs |
| The end of an interrupt is told to KVM through shared memory, and the card hears of new buffers once for every 64 | the same | 11.7 µs | 10.5 µs |
| A program that answers gets no confirmation sent ahead of its answer | the same | 10.5 µs | 8.9 µs |
| | 1 connection | 38 µs | 36 µs |
| Connections take turns with the pairs of queues when they begin, and a stream stays with its pair | 4 connections, out of the guest | 12.4 GB/s | 21 GB/s |
| | into the guest | 7.8 GB/s | 23 GB/s |
| The end of one write and the start of the next go in one packet | 1 connection, out of the guest | 5.8 GB/s | 6.8 GB/s |

The last six are from two or three runs each while counting exits, one change on top of the other. The last of them didn't show in the nine boots of the table above. The first two were read off single runs under `tools/profile.py`, which slows everything a little, the third off `test/netbench.sh`.

**Losses that never happened.** Out of the guest, bernel sent 400 to 700 packets again in half a second, and Linux none. Two mistakes of ours: two processors that sent for one connection could overtake each other between the connection and the card, and a confirmation that only told of another window was taken for the sign of a hole. Each time the window was cut. Now nothing is sent again there. The window also grows by the bytes that were confirmed, not by the number of confirmations.

## Tried and undone

| Idea | What came of it |
|---|---|
| Taking packets in from `schedule` instead of a thread, by itself | after the kernel's faster wake-ups no difference beyond the noise: 45.5 and 44.6 µs. In use now, with a pair of queues for each processor |
| A thread that takes over a pair of queues while a stream comes in, so that packets and the program have a processor each | into the guest 5.0 instead of 5.5 GB/s, with 4 connections 5.2 instead of 8.7 |
| The packets of a stream follow the program to whichever processor it runs on | they overtake each other on the way. Into the guest 1.6 to 4.6 GB/s |
| A window of 4 MiB instead of 1 | into the guest 6.8 instead of 5.4 GB/s before the other changes, nothing beyond the noise with 4 connections. To be tried again |
| Chunks as long as the longest packet, so none leaves a small rest | 4.6 against 4.7 GB/s without |
