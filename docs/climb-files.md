# The climb: files

Every row of `test/fsbench.sh`, against Linux 7.0.0-44 with its mitigations on, until bernel is ahead in all of them. One change at a time: it stays when its row wins by more than the noise, no other row loses by more than its noise, and every test passes, the power cuts included. What was tried and didn't help is listed here too, so nobody tries it again.

How to read the table: the first three numbers are medians. The factor is bernel's speed divided by that of the fastest Linux in the same round on the same machine; then its lowest and highest value over all rounds. Only the factor counts, since machines of one type differ by up to four times.

**What is timed.** 16 processors, 4 GiB, a virtio disk that is a file in the host's memory. So these are the kernels and the virtual machine's exits, not a drive, and a flush costs only the way there and back. A drive makes the `fsync` rows equal for everyone who really waits for it, and bernel does.

**Noise.** Two runs of the same build, two rounds each: the factors differ by 20% in the middle and by up to twice in the worst rows (cold reads, `stat` of 100,000, `mkdir` with 16 processes). A smaller win needs more rounds.

**The second set of inputs** (`-s 2`: pieces of 1,000 and 200 bytes, chunks of 96 KiB, another file size; also `-c 4`) is only run after every ten changes.

## Start

Two rounds on each of two machines, December 23, 2026.

```
                                                       bernel    Linux      XFS
ext4  open+close                                x1        493     2148     1921 ns      2.80x  1.26 to 5.96
tmpfs open+close                                x1        502     2102        - ns      3.57x  0.92 to 7.04
ext4  open+close, 5 deep                        x1        703     2464     2535 ns      2.61x  1.03 to 5.07
tmpfs open+close, 5 deep                        x1        711     2570        - ns      3.53x  0.96 to 6.05
ext4  open+close, one file for all              x1        602     2512     2130 ns      3.16x  1.08 to 5.90
tmpfs open+close, one file for all              x1        524     2238        - ns      4.02x  1.53 to 6.73
ext4  stat                                      x1        466     1103      986 ns      1.88x  0.92 to 2.97
tmpfs stat                                      x1        399      937        - ns      2.21x  0.93 to 4.20
ext4  stat, 5 deep                              x1        500     1410     1370 ns      1.77x  1.00 to 3.62
tmpfs stat, 5 deep                              x1        560     1281        - ns      2.27x  0.92 to 3.19
ext4  stat, not there                           x1        322      545      568 ns      1.51x  0.75 to 2.14
tmpfs stat, not there                           x1        278     1381        - ns      5.02x  2.64 to 9.17
ext4  fstat                                     x1        223      421      429 ns      1.62x  0.90 to 2.52
tmpfs fstat                                     x1        203      460        - ns      2.21x  1.26 to 2.97
ext4  read 4K, cached                           x1        266      568      583 ns      1.95x  1.03 to 2.84
tmpfs read 4K, cached                           x1        238      531        - ns      2.22x  1.02 to 3.80
ext4  write 4K over old                         x1        278      877     1303 ns      2.86x  1.33 to 4.02
tmpfs write 4K over old                         x1        268      740        - ns      2.26x  0.97 to 5.34
ext4  read 100 bytes, cached                    x1        186      452      515 ns      1.89x  0.95 to 3.81
tmpfs read 100 bytes, cached                    x1        187      509        - ns      2.35x  1.04 to 4.81
ext4  append 100 bytes                          x1        264      827     1218 ns      2.85x  1.44 to 3.93
tmpfs append 100 bytes                          x1        250      726        - ns      2.82x  1.25 to 4.62
ext4  append 4K                                 x1       2180     3941     3139 ns      1.97x  0.45 to 2.51
tmpfs append 4K                                 x1       1313     2933        - ns      2.28x  1.16 to 3.09
ext4  create                                    x1      11171    19850    19264 ns      1.38x  1.16 to 1.94
tmpfs create                                    x1       1386     6062        - ns      3.46x  1.79 to 8.22
ext4  rename                                    x1       5867    20720    14549 ns      1.99x  1.41 to 3.50
tmpfs rename                                    x1       1664     5252        - ns      3.30x  1.79 to 5.44
ext4  delete                                    x1       3882    10670    16825 ns      2.68x  1.57 to 3.71
tmpfs delete                                    x1       1112     4122        - ns      3.19x  2.13 to 8.47
ext4  mkdir+rmdir                               x1       9844    35135    23741 ns      1.97x  0.89 to 3.34
tmpfs mkdir+rmdir                               x1       1532     6854        - ns      4.06x  1.73 to 7.80
ext4  write a small file                        x1       2081    65400    74205 ns     29.75x  16.83 to 34.99
tmpfs write a small file                        x1       1869     7650        - ns      3.94x  1.58 to 6.65
ext4  append 4K+fsync                           x1     456150   804450   517150 ns      1.24x  0.47 to 1.34
ext4  write 4K+fdatasync                        x1     129910   132000   124735 ns      0.94x  0.74 to 1.21  LOST
ext4  create+write+fsync                        x1     423550   744100   532400 ns      1.16x  0.86 to 1.64
ext4  open+close                                x16        65      163      167 ns      2.44x  1.30 to 3.43
tmpfs open+close                                x16      63.2      170        - ns      2.55x  1.40 to 4.07
ext4  open+close, 5 deep                        x16      74.8      191      199 ns      2.38x  1.42 to 3.32
tmpfs open+close, 5 deep                        x16      72.6      211        - ns      2.74x  1.35 to 5.00
ext4  open+close, one file for all              x16       255      328      406 ns      1.27x  1.00 to 1.65
tmpfs open+close, one file for all              x16       261      372        - ns      1.43x  1.17 to 2.04
ext4  stat                                      x16      63.8     68.7     73.6 ns      1.01x  0.45 to 1.59
tmpfs stat                                      x16        58     77.4        - ns      1.30x  0.45 to 2.16
ext4  stat, 5 deep                              x16      70.5     92.7      106 ns      1.19x  0.56 to 1.82
tmpfs stat, 5 deep                              x16      69.9     95.5        - ns      1.30x  0.55 to 2.27
ext4  stat, not there                           x16      21.2       38     40.5 ns      1.49x  0.81 to 2.42
tmpfs stat, not there                           x16      22.3      116        - ns      4.99x  3.25 to 6.52
ext4  fstat                                     x16      15.4     32.5     32.8 ns      1.75x  1.26 to 2.64
tmpfs fstat                                     x16      17.1     38.1        - ns      1.96x  1.06 to 3.03
ext4  read 4K, cached                           x16      21.6     39.2     44.4 ns      1.56x  0.93 to 2.43
tmpfs read 4K, cached                           x16        23     47.4        - ns      1.82x  0.88 to 3.15
ext4  write 4K over old                         x16      21.2     58.3       97 ns      2.26x  1.38 to 3.65
tmpfs write 4K over old                         x16      21.6     59.8        - ns      2.41x  1.12 to 3.99
ext4  read 100 bytes, cached                    x16      13.3     35.5     42.8 ns      2.29x  1.34 to 3.24
tmpfs read 100 bytes, cached                    x16      13.6     36.9        - ns      2.37x  1.12 to 4.45
ext4  append 100 bytes                          x16        26     64.5     89.8 ns      1.97x  1.36 to 3.04
tmpfs append 100 bytes                          x16      26.2     62.5        - ns      1.69x  1.04 to 3.64
ext4  append 4K                                 x16       140      324      299 ns      1.90x  1.12 to 4.08
tmpfs append 4K                                 x16       122      318        - ns      1.52x  0.94 to 3.53
ext4  create                                    x16      5706    11060    16826 ns      1.88x  1.48 to 1.94
tmpfs create                                    x16       332      841        - ns      2.19x  1.73 to 4.36
ext4  delete                                    x16     10400     4081    30475 ns      0.51x  0.46 to 0.58  LOST
tmpfs delete                                    x16       209      738        - ns      3.37x  2.98 to 5.85
ext4  mkdir+rmdir                               x16     12530     6202   196715 ns      0.45x  0.22 to 0.77  LOST
tmpfs mkdir+rmdir                               x16       190     1533        - ns      8.67x  6.31 to 8.79
ext4  write a small file                        x16      1582    10532    16952 ns      6.95x  3.89 to 9.50
tmpfs write a small file                        x16       187     1838        - ns      9.91x  7.38 to 12.50
ext4  append 4K+fsync                           x16    116150   138550   208100 ns      1.12x  0.92 to 1.33
ext4  write 4K+fdatasync                        x16     23190    33535    73130 ns      1.38x  0.66 to 1.49
ext4  create+write+fsync                        x16    135540   120125   181250 ns      0.91x  0.67 to 1.23  LOST
ext4  write a new file, 1 MB at a time, safe    x1        865     1160     1849 MB/s    0.45x  0.25 to 0.69  LOST
tmpfs write a new file, 1 MB at a time, safe    x1       3391     2136        - MB/s    1.81x  1.06 to 4.41
ext4  read in order, cold                       x1       1721     5722     6340 MB/s    0.23x  0.13 to 0.36  LOST
ext4  read in order, cached                     x1      10218    16900    18640 MB/s    0.55x  0.53 to 0.56  LOST
tmpfs read in order, cached                     x1       9804    11024        - MB/s    0.93x  0.59 to 1.75  LOST
ext4  write in order over old, not safe yet     x1       2561    11572    20395 MB/s    0.12x  0.11 to 0.16  LOST
tmpfs write in order over old, not safe yet     x1      13164     9129        - MB/s    1.52x  0.99 to 2.32
ext4  read 4K anywhere, cached                  x1       1172     1176     1242 ns      1.04x  0.63 to 1.16
tmpfs read 4K anywhere, cached                  x1       1083     1337        - ns      1.17x  0.85 to 2.69
ext4  read 4K anywhere, cold                    x1     107585    83590    86085 ns      0.70x  0.45 to 1.02  LOST
ext4  write 4K anywhere                         x1       1051     2488     2591 ns      2.02x  1.38 to 2.72
tmpfs write 4K anywhere                         x1        969     1368        - ns      1.29x  1.04 to 3.90
ext4  read in order, cold                       x16      1598    11800    12015 MB/s    0.12x  0.02 to 0.16  LOST
ext4  read in order, cached                     x16     62840    69255    73085 MB/s    0.84x  0.42 to 1.03  LOST
tmpfs read in order, cached                     x16     71800    53285        - MB/s    1.51x  1.05 to 1.93
ext4  write in order over old, not safe yet     x16      2214     6874    10946 MB/s    0.19x  0.16 to 0.26  LOST
tmpfs write in order over old, not safe yet     x16      9094     8163        - MB/s    1.21x  1.06 to 1.29
ext4  read 4K anywhere, cached                  x16      77.8     98.2      131 ns      1.12x  0.92 to 1.32
tmpfs read 4K anywhere, cached                  x16      76.5     99.6        - ns      1.27x  0.95 to 2.47
ext4  read 4K anywhere, cold                    x16     18095    16785    15614 ns      0.92x  0.34 to 1.14  LOST
ext4  write 4K anywhere                         x16      2773     3930     4220 ns      1.37x  1.05 to 1.70
tmpfs write 4K anywhere                         x16      2684     2491        - ns      0.90x  0.68 to 1.35  LOST
ext4  create 100000 in one folder               x1      19000    24285    19426 ns      0.77x  0.56 to 1.39  LOST
tmpfs create 100000 in one folder               x1       4672     5808        - ns      1.26x  0.45 to 3.42
ext4  list 100000, cold                         x1         71      102     35.3 ms      0.47x  0.34 to 0.55  LOST
tmpfs list 100000, cold                         x1        579     40.7        - ms      0.11x  0.04 to 0.13  LOST
ext4  list 100000, again                        x1       2.03     28.7     9.43 ms      3.48x  3.07 to 6.02
tmpfs list 100000, again                        x1        607     39.3        - ms      0.09x  0.04 to 0.15  LOST
ext4  stat one of 100000                        x1      98555    21480   122355 ns      0.17x  0.09 to 0.32  LOST
tmpfs stat one of 100000                        x1       1634     2156        - ns      1.06x  0.93 to 2.23
ext4  stat one of 100000                        x16     53720      790    50730 ns      0.01x  0.01 to 0.03  LOST
tmpfs stat one of 100000                        x16       131      163        - ns      1.07x  0.77 to 1.99
ext4  delete 100000 from one folder             x1      13476    14294    31060 ns      0.95x  0.90 to 1.12  LOST
tmpfs delete 100000 from one folder             x1       3956     5547        - ns      1.40x  0.81 to 3.10
ext4  rename                                    x16     10010     1965     1666 ns      0.10x  0.09 to 0.11  LOST
tmpfs rename                                    x16      5741     1226        - ns      0.22x  0.20 to 0.26  LOST
tmpfs read in order, first time                 x1       8092    10946        - MB/s    0.88x  0.60 to 2.02  LOST
tmpfs read in order, first time                 x16     39225    50695        - MB/s    0.91x  0.20 to 1.35  LOST
won 84, lost 26, rounds 4
```

## Kept

Each line is old against new, booted in turns on two machines. The factor is the new speed divided by the old one in the same turn: the middle, and the lowest and highest.

1. **Inodes come from the disk 128 KiB at a time.** `stat` in a folder of 100,000 with a cold cache read 4 KiB per inode, though its neighbors are wanted next. One of 100,000 with 16 processes 22x and 9.8x (7.0 to 50), with one 1.6x and 15x (1.3 to 18), creating them 3.6x and 1.6x (1.1 to 4.8), deleting them 4.8x and 1.3x (1.1 to 5.2).
2. **A listing in `tmpfs` goes on where it stopped.** It searched the folder from its first name for every 4 KiB of names. Now the open folder holds the name it goes on with. Listing 100,000: 96x and 28x (12 to 120).
3. **Reading ahead goes 2 MiB, not 512 KiB**, so eight requests are under way instead of two. Reading in order with a cold cache, one process: 1.34x and 1.32x (0.71 to 2.04).
4. **Pages the disk or a program fills completely aren't zeroed first.** Reading in order with a cold cache: 1.21x and 1.08x with one process (0.84 to 1.53), 1.15x and 1.17x with 16.
5. **Writing back starts in the background, at 10% of memory, and a writer helps from 20% on.** Those are Linux's limits. Before, a writer wrote everything back itself from 12.5% on, and waited. Writing 512 MiB in order over old data: 3.7x and 4.1x with one process, 3.8x and 3.7x with 16 (3.0 to 4.6). A part of that is only that the file now stays below the limit, as on Linux: how fast data reaches the disk is the row "write a new file, safe", which didn't change.
6. **The tree of dirty pages is marked once per write**, not once per page. It won nothing before change 5 and wins now: writing in order over old data 1.14x and 1.24x with one process (0.86 to 1.96), 1.12x and 1.18x with 16 (1.06 to 1.40).

## Tried and undone

- **`tmpfs` names in a tree by number** instead of a list. Listing 100,000 names won as much as with change 2, but `mkdir` and `rmdir` lost 30 to 48% on both machines, surely: an empty folder built and dropped levels of the tree each time.
- **Requests offered in batches with one ring of the bell.** The profile put 23% of a cold read into ringing, which leaves the virtual machine. But reading in order lost 16 and 26%, and no row won: the first request waited until the last was ready, and the disk had nothing to do meanwhile. The device already says when it needn't be rung.
- **Marking the tree of dirty pages once per write** instead of once per page, before change 5: 1.03x and 1.05x, inside the noise, because the writer slept most of the time. It became change 6.
