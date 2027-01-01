# The network: from the card to the program

A design, written before the code. Most of it is built, and [STATUS.md](../STATUS.md) says what is missing, CUBIC and timestamps for example. The aim is one copy and no shared lock between the card and the program, on 16 processors. *(open)* marks what has to be measured before it is settled.

## One packet's way in

1. **The card writes into page frames.** Each processor has its own pair of virtio queues. It gives the card whole frames, and the card puts up to 64 KiB of one connection into several of them, if it can join packets (`GUEST_TSO`, `MRG_RXBUF`).
2. **The interrupt only notes it.** It turns off further interrupts of that queue and marks the processor as having work.
3. **The work is done at the kernel's edge**, on the same processor: before returning to a program, before going idle, or when the running thread sleeps. No kernel code is interrupted for it, so no lock is held there, and ordinary spin locks are enough. There is no network thread: a packet for a program that sleeps costs one switch, not two.
4. **The headers are checked once, in one place.** The first 128 bytes at most are copied next to the packet's record and read only through functions that know their length. Nothing else reads a header.
5. **The connection is found without a lock**, in a table of addresses and ports. Entries are freed by `retire`, like names.
6. **The frames are hung into the connection's queue.** `recv` copies from them to the program. That is the only copy.

## And out

1. `send` copies once, from the program into frames that belong to the connection. They stay until the other side has confirmed them, so sending again costs no copy.
2. The card gets the header and those frames as one piece of up to 64 KiB, and cuts it into packets itself (`HOST_TSO`), checksums included. Without that feature the kernel cuts, at the last moment.
3. *Works.* `sendfile` shares the frames of the page cache instead of copying. So a file goes from the disk to the card without the kernel touching its bytes.
4. A virtio card answers on the queue that last sent for that connection. With questions and answers that is the queue of the processor where the program runs. A stream keeps the queue it began with, since what is under way on two queues can overtake each other, and connections take turns with them.

## Who may touch what

| What | How |
|---|---|
| queues, frames for the card, timers, lists of work | each processor has its own; nobody else touches them |
| table of connections, routes, neighbors, addresses | read without a lock, freed by `retire`; a lock per chain to change them |
| one connection | a spin lock, held for short and never while copying. If it is taken when a packet comes, the packet goes on the connection's list, and whoever holds the lock sees to it before letting go. So no processor ever waits for one |
| connections waiting for `accept` | a list per processor for each listening socket; `accept` looks at its own first |
| memory | counted per processor and added up now and then, as the page cache does |

A program that reads and a card that delivers meet at two numbers, "written up to" and "read up to". Only when the queue is empty or full does one have to wake the other.

## TCP

Written from the RFCs: 9293 (TCP), 7323 (timestamps, large windows), 2018 and 6675 (selective acknowledgment), 8985 (finding losses by time), 9438 (CUBIC), 5681, 6298 (retransmission timer), 5961 and 6528 (against forged packets and guessed numbers), 4987 (floods of half-open connections, with cookies), 2923 and 4821 (ways that lose long packets without a word).

- One wheel holds the timers of all connections: 256 slots of 4 ms, each with a lock, and one thread that sleeps until the end of the next slot that holds something. A connection that only waits for its keepalive wakes it about once a second. Most timers are moved long before they fire, so moving one further away is only a store, and an active connection touches the wheel about every 40 ms.
- Windows grow with what the program reads, up to a share of memory. When memory is short, windows shrink and nothing is dropped that was confirmed.
- A closed connection leaves a small record behind for `TIME_WAIT`, not the whole thing.

## Within one machine

- **Loopback** hands the frames over as they are: no card, no checksum, no cutting. It goes through the same list of work, so two sides never call into each other.
- **Unix sockets** come first, because bsys needs them. Streams, datagrams and sequenced packets, names in the file system and abstract ones, credentials, and passing descriptors. Descriptors in flight can hold each other in a circle; one that only such a circle can reach is found and closed.

## What an attacker controls

Everything after the wire. So: every length is checked before it is used, in the one place that reads headers. Every queue has a limit. Tables are hashed with a secret. No packet makes the kernel allocate more than itself before the other side has proven that it receives answers. A fuzzer feeds broken and well-formed packets into step 4 from the first day, first inside the kernel and then through a real card.

## What the kernel side has to provide

- `io_work()`, called from `schedule` when a word of this processor says so. An interrupt sets that word and `C_YIELD`, so system calls pay nothing for it. Within the machine it isn't needed: who sends works through the packets itself before its call returns, with no lock held.
- Buffers in several pieces, for `sendmsg` and `recvmsg`: `io/pieces.blood`.
- `SIGPIPE` and `SIGURG` to a process, from a thread.

## Order of work

1. *Done.* Unix sockets, with the calls all sockets share. Compared with Linux line by line, like `paths`.
2. *Done.* Loopback with UDP, then TCP. The same programs on both kernels.
3. *Works, not fast yet.* virtio-net, ARP, IPv4, ICMP. bernel talks to Linux through a real card, with losses, reordering and duplicates made on purpose. Each processor has its pair of queues. No pieces of longer packets yet.
4. IPv6 over a card. *Done:* `rtnetlink` for `ip` and the C libraries. DHCP stays a program, for which there are packet sockets.
5. `splice`, `sendmmsg`, `io_uring` for sockets.

## Measured from the start

Against Linux with its defenses on, in turns on the same quiet machine: one byte there and back with 1 and 16 connections, bulk data one way with 1 and 16, connections opened and closed per second, small datagrams per second, and the same over Unix sockets. Each over loopback and over a card with `vhost`. Lost rows stay in the table.

## Open

- Joining packets in the kernel when the card can't. It saves work per packet and costs a wait. *(open)*
- How long an idle processor should look for new packets before it sleeps. Waking it costs an exit from the virtual machine. *(open)*
- Whether `accept` should prefer connections that arrived on its processor strictly, or only at first. *(open)*
