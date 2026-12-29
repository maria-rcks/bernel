# The climb: files

Every row of `test/fsbench.sh`, against Linux 7.0.0-44 with its mitigations on, until bernel is ahead in all of them. One change at a time: it stays when its row wins by more than the noise, no other row loses by more than its noise, and every test passes, the power cuts included. What was tried and didn't help is listed here too, so nobody tries it again.

How to read the table: the first three numbers are medians. The factor is bernel's speed divided by that of the fastest Linux in the same round on the same machine; then its lowest and highest value over all rounds. Only the factor counts, since machines of one type differ by up to four times.

**What is timed.** 16 processors, 4 GiB, a virtio disk that is a file in the host's memory. So these are the kernels and the virtual machine's exits, not a drive, and a flush costs only the way there and back. A drive makes the `fsync` rows equal for everyone who really waits for it, and bernel does.

**Noise.** What a machine's host gives to others decides most. On a busy one, bernel against itself was off by 9% per pair of boots; on a quiet one by 7%, and the middle of four or more pairs by 4%, or 10 to 16% in the worst tenth of the rows. Fixing virtual processors to real ones changed nothing. So results name the time that was stolen from the machine, a change needs at least four pairs, and it counts as a win when the middle is above 1.1 and four of five pairs agree.

**The second set of inputs** (`-s 2`: pieces of 1,000 and 200 bytes, chunks of 96 KiB, another file size; also `-c 4`) is only run after every ten changes.

## Start

Commit 66bc0c6, two rounds on each of two quiet machines, December 23, 2026: 65 won, 45 lost.

An earlier table here said 84 to 26. It was wrong: those machines were busy, and that slowed Linux down more than bernel. `stat` took Linux 1,100 ns there and takes it 260 ns on a quiet machine.

```
                                                       bernel    Linux      XFS
ext4  open+close                                x1        323      511      451 ns      1.37x  1.27 to 1.40
tmpfs open+close                                x1        320      422        - ns      1.30x  0.91 to 1.44
ext4  open+close, 5 deep                        x1        379      565      618 ns      1.48x  1.45 to 1.50
tmpfs open+close, 5 deep                        x1        391      520        - ns      1.30x  1.20 to 1.87
ext4  open+close, one file for all              x1        344      498      494 ns      1.42x  1.36 to 1.52
tmpfs open+close, one file for all              x1        353      465        - ns      1.28x  1.24 to 1.56
ext4  stat                                      x1        252      261      280 ns      1.02x  1.00 to 1.05
tmpfs stat                                      x1        255      286        - ns      1.11x  1.04 to 1.19
ext4  stat, 5 deep                              x1        316      369      394 ns      1.17x  1.04 to 1.24
tmpfs stat, 5 deep                              x1        322      369        - ns      1.15x  1.14 to 1.17
ext4  stat, not there                           x1        154      168      158 ns      1.01x  0.91 to 1.04
tmpfs stat, not there                           x1        164      475        - ns      3.11x  2.55 to 3.32
ext4  fstat                                     x1        139      164      160 ns      1.14x  1.08 to 1.26
tmpfs fstat                                     x1        136      175        - ns      1.23x  1.19 to 1.63
ext4  read 4K, cached                           x1        177      208      197 ns      1.02x  0.95 to 1.22
tmpfs read 4K, cached                           x1        178      164        - ns      0.93x  0.88 to 0.99  LOST
ext4  write 4K over old                         x1        175      245      367 ns      1.36x  1.26 to 1.86
tmpfs write 4K over old                         x1        178      190        - ns      1.07x  1.05 to 1.15
ext4  read 100 bytes, cached                    x1        127      142      163 ns      1.07x  1.05 to 1.23
tmpfs read 100 bytes, cached                    x1        128      118        - ns      0.94x  0.91 to 1.04  LOST
ext4  append 100 bytes                          x1        174      222      364 ns      1.26x  1.20 to 1.37
tmpfs append 100 bytes                          x1        161      182        - ns      1.13x  0.94 to 1.20
ext4  append 4K                                 x1        690     1190     1054 ns      1.44x  1.21 to 2.09
tmpfs append 4K                                 x1        596      916        - ns      1.41x  1.08 to 2.13
ext4  create                                    x1       6004     7030     6480 ns      1.07x  1.04 to 1.12
tmpfs create                                    x1        976     1740        - ns      1.78x  1.62 to 1.91
ext4  rename                                    x1       3445     8234     5787 ns      1.78x  1.38 to 2.24
tmpfs rename                                    x1        925     2268        - ns      2.46x  1.49 to 3.26
ext4  delete                                    x1       2610     3844     6422 ns      1.63x  1.39 to 1.92
tmpfs delete                                    x1        655     1819        - ns      2.78x  2.20 to 3.74
ext4  mkdir+rmdir                               x1       6533    10244     6576 ns      0.97x  0.93 to 1.26  LOST
tmpfs mkdir+rmdir                               x1       1060     2301        - ns      2.24x  1.74 to 2.44
ext4  write a small file                        x1       1298    25320    41885 ns     19.61x  18.98 to 21.91
tmpfs write a small file                        x1       1053     1838        - ns      1.75x  1.48 to 2.05
ext4  append 4K+fsync                           x1     180650   211600   154800 ns      0.84x  0.80 to 1.15  LOST
ext4  write 4K+fdatasync                        x1      62650    50425    52750 ns      0.76x  0.65 to 1.25  LOST
ext4  create+write+fsync                        x1     193850   194150   173900 ns      0.89x  0.69 to 1.14  LOST
ext4  open+close                                x16      39.8       71     58.7 ns      1.51x  1.36 to 1.55
tmpfs open+close                                x16      40.3     61.6        - ns      1.54x  1.18 to 1.77
ext4  open+close, 5 deep                        x16      46.3     75.8     66.8 ns      1.48x  1.40 to 1.53
tmpfs open+close, 5 deep                        x16      47.1     68.5        - ns      1.44x  1.24 to 1.70
ext4  open+close, one file for all              x16       179      239      267 ns      1.21x  0.95 to 1.76
tmpfs open+close, one file for all              x16       173      221        - ns      1.22x  1.01 to 1.35
ext4  stat                                      x16      41.5     22.5       21 ns      0.51x  0.34 to 0.62  LOST
tmpfs stat                                      x16      42.2       21        - ns      0.50x  0.46 to 0.65  LOST
ext4  stat, 5 deep                              x16      46.1     30.8     32.4 ns      0.64x  0.46 to 0.74  LOST
tmpfs stat, 5 deep                              x16      47.2     28.7        - ns      0.61x  0.54 to 0.79  LOST
ext4  stat, not there                           x16      13.2     12.7     12.4 ns      0.93x  0.88 to 0.97  LOST
tmpfs stat, not there                           x16      13.3     50.3        - ns      3.81x  3.61 to 4.11
ext4  fstat                                     x16      10.4     13.1     12.3 ns      1.13x  1.07 to 1.21
tmpfs fstat                                     x16      10.8     12.4        - ns      1.16x  1.03 to 1.17
ext4  read 4K, cached                           x16      15.1       14       15 ns      0.94x  0.86 to 0.96  LOST
tmpfs read 4K, cached                           x16      14.1     12.1        - ns      0.88x  0.81 to 0.95  LOST
ext4  write 4K over old                         x16      13.5     18.4     27.1 ns      1.36x  1.31 to 1.41
tmpfs write 4K over old                         x16      12.8     13.7        - ns      1.05x  0.99 to 1.18
ext4  read 100 bytes, cached                    x16      8.98     11.7     12.1 ns      1.23x  1.15 to 1.33
tmpfs read 100 bytes, cached                    x16      8.95     8.72        - ns      0.99x  0.93 to 1.08  LOST
ext4  append 100 bytes                          x16      16.7     21.6     31.3 ns      1.35x  0.82 to 1.53
tmpfs append 100 bytes                          x16      15.9     16.5        - ns      1.07x  0.84 to 1.25
ext4  append 4K                                 x16       107      118      111 ns      0.99x  0.71 to 1.06  LOST
tmpfs append 4K                                 x16      74.1      102        - ns      1.47x  0.92 to 1.70
ext4  create                                    x16      2467     4662     4922 ns      1.79x  1.61 to 2.12
tmpfs create                                    x16       238      488        - ns      1.72x  1.56 to 2.38
ext4  rename                                    x16      8339     1002      953 ns      0.11x  0.08 to 0.15  LOST
tmpfs rename                                    x16      3280      814        - ns      0.23x  0.18 to 0.27  LOST
ext4  delete                                    x16      4698     2898     8517 ns      0.62x  0.56 to 0.67  LOST
tmpfs delete                                    x16       144      456        - ns      3.03x  2.49 to 3.63
ext4  mkdir+rmdir                               x16      5617     4000    41760 ns      0.66x  0.59 to 0.82  LOST
tmpfs mkdir+rmdir                               x16       134     1069        - ns      6.69x  5.23 to 8.85
ext4  write a small file                        x16       824     8524     8155 ns      9.56x  6.66 to 10.82
tmpfs write a small file                        x16       119     1201        - ns     10.19x  7.78 to 11.15
ext4  append 4K+fsync                           x16     53860    66140    49130 ns      0.85x  0.81 to 1.03  LOST
ext4  write 4K+fdatasync                        x16     11270    15305    14520 ns      1.32x  1.26 to 1.42
ext4  create+write+fsync                        x16     55990    54310    54665 ns      0.98x  0.88 to 1.03  LOST
ext4  write a new file, 1 MB at a time, safe    x1       2062     2710     3322 MB/s    0.57x  0.34 to 0.70  LOST
tmpfs write a new file, 1 MB at a time, safe    x1       8285     6266        - MB/s    1.28x  0.92 to 1.82
ext4  read in order, cold                       x1       2942     9817     9463 MB/s    0.28x  0.27 to 0.36  LOST
ext4  read in order, cached                     x1      17735    30745    28710 MB/s    0.60x  0.52 to 0.67  LOST
tmpfs read in order, cached                     x1      13410    24160        - MB/s    0.56x  0.44 to 0.62  LOST
ext4  write in order over old, not safe yet     x1       3862    17745    29835 MB/s    0.13x  0.11 to 0.15  LOST
tmpfs write in order over old, not safe yet     x1      20740    15000        - MB/s    1.35x  1.29 to 1.45
ext4  read 4K anywhere, cached                  x1        723      521      491 ns      0.66x  0.59 to 0.68  LOST
tmpfs read 4K anywhere, cached                  x1        665      588        - ns      0.86x  0.68 to 1.07  LOST
ext4  read 4K anywhere, cold                    x1      40685    32075    36725 ns      0.83x  0.50 to 0.96  LOST
ext4  write 4K anywhere                         x1        671      939      933 ns      1.36x  1.26 to 1.46
tmpfs write 4K anywhere                         x1        556      580        - ns      1.07x  0.70 to 1.43
ext4  read in order, cold                       x16      7754    12420    12365 MB/s    0.59x  0.46 to 0.66  LOST
ext4  read in order, cached                     x16     69115    60030    59125 MB/s    1.05x  0.91 to 1.32
tmpfs read in order, cached                     x16     72200    61650        - MB/s    1.24x  0.86 to 1.35
ext4  write in order over old, not safe yet     x16      3546    12950    16425 MB/s    0.22x  0.21 to 0.22  LOST
tmpfs write in order over old, not safe yet     x16     17020    13170        - MB/s    1.30x  1.03 to 1.40
ext4  read 4K anywhere, cached                  x16      69.1     66.7     98.5 ns      0.92x  0.79 to 1.01  LOST
tmpfs read 4K anywhere, cached                  x16      66.5     69.2        - ns      1.02x  0.83 to 1.21
ext4  read 4K anywhere, cold                    x16      6055     7898     6832 ns      1.11x  0.93 to 1.24
ext4  write 4K anywhere                         x16      1622     1788     1934 ns      1.10x  0.99 to 1.24
tmpfs write 4K anywhere                         x16      1624     1148        - ns      0.66x  0.62 to 0.75  LOST
ext4  create 100000 in one folder               x1       9478     7990     6705 ns      0.72x  0.66 to 0.76  LOST
tmpfs create 100000 in one folder               x1       3328     1776        - ns      0.56x  0.48 to 0.64  LOST
ext4  list 100000, cold                         x1       30.3     42.9     11.6 ms      0.37x  0.34 to 0.42  LOST
tmpfs list 100000, cold                         x1        194     26.8        - ms      0.14x  0.12 to 0.15  LOST
ext4  list 100000, again                        x1       1.28     13.3     3.39 ms      2.80x  2.53 to 3.48
tmpfs list 100000, again                        x1        204       27        - ms      0.13x  0.10 to 0.14  LOST
ext4  stat one of 100000                        x1      36750     4083    30250 ns      0.13x  0.09 to 0.14  LOST
tmpfs stat one of 100000                        x1       1291     1152        - ns      0.87x  0.84 to 1.38  LOST
ext4  stat one of 100000                        x16     16510      204    12690 ns      0.01x  0.01 to 0.02  LOST
tmpfs stat one of 100000                        x16      95.8     72.2        - ns      0.74x  0.66 to 0.84  LOST
ext4  delete 100000 from one folder             x1       6258     5489     8860 ns      0.87x  0.73 to 1.03  LOST
tmpfs delete 100000 from one folder             x1       2906     2552        - ns      0.92x  0.85 to 1.17  LOST
tmpfs read in order, first time                 x1      14135    24745        - MB/s    0.60x  0.50 to 0.64  LOST
tmpfs read in order, first time                 x16     58855    49280        - MB/s    1.25x  0.67 to 6.84
won 65, lost 45, rounds 4
```

## After six changes

The same machines, a few minutes earlier: 63 won, 47 lost. The rows that were worked on are 1.8 to 30 times as fast as at the start, but only four of them passed Linux; some rows near 1.0 went the other way, which is within the noise.

```
                                                       bernel    Linux      XFS
ext4  open+close                                x1        334      434      453 ns      1.33x  1.09 to 1.37
tmpfs open+close                                x1        331      426        - ns      1.29x  1.27 to 1.56
ext4  open+close, 5 deep                        x1        383      531      624 ns      1.37x  0.99 to 1.40
tmpfs open+close, 5 deep                        x1        397      525        - ns      1.35x  1.24 to 1.81
ext4  open+close, one file for all              x1        346      466      560 ns      1.36x  1.27 to 1.48
tmpfs open+close, one file for all              x1        346      481        - ns      1.40x  1.22 to 1.55
ext4  stat                                      x1        265      263      280 ns      0.98x  0.93 to 1.03  LOST
tmpfs stat                                      x1        256      301        - ns      1.11x  0.99 to 1.19
ext4  stat, 5 deep                              x1        346      368      364 ns      1.00x  0.98 to 1.15  LOST
tmpfs stat, 5 deep                              x1        330      361        - ns      1.09x  1.03 to 1.30
ext4  stat, not there                           x1        145      152      161 ns      0.99x  0.94 to 1.05  LOST
tmpfs stat, not there                           x1        161      486        - ns      3.01x  2.23 to 3.54
ext4  fstat                                     x1        132      159      150 ns      1.12x  1.09 to 1.15
tmpfs fstat                                     x1        149      158        - ns      1.04x  0.99 to 1.17
ext4  read 4K, cached                           x1        173      168      177 ns      0.97x  0.93 to 1.03  LOST
tmpfs read 4K, cached                           x1        181      159        - ns      0.86x  0.78 to 0.90  LOST
ext4  write 4K over old                         x1        177      220      360 ns      1.25x  1.19 to 1.37
tmpfs write 4K over old                         x1        185      190        - ns      1.04x  0.83 to 1.14
ext4  read 100 bytes, cached                    x1        136      143      174 ns      1.07x  0.93 to 1.29
tmpfs read 100 bytes, cached                    x1        128      122        - ns      0.90x  0.86 to 1.04  LOST
ext4  append 100 bytes                          x1        184      212      317 ns      1.11x  1.05 to 1.85
tmpfs append 100 bytes                          x1        167      201        - ns      1.18x  1.03 to 1.39
ext4  append 4K                                 x1        666     1210      983 ns      1.49x  1.33 to 1.77
tmpfs append 4K                                 x1        640      829        - ns      1.32x  1.02 to 1.74
ext4  create                                    x1       3386     9104     6311 ns      1.89x  1.41 to 2.13
tmpfs create                                    x1       1014     1776        - ns      1.78x  1.25 to 2.13
ext4  rename                                    x1       3451     9054     7174 ns      1.78x  1.43 to 2.49
tmpfs rename                                    x1       1068     2077        - ns      1.88x  1.66 to 2.44
ext4  delete                                    x1       2602     4173     6728 ns      1.58x  1.26 to 1.94
tmpfs delete                                    x1        921     1994        - ns      2.30x  1.13 to 3.77
ext4  mkdir+rmdir                               x1       7515    10246     7302 ns      0.98x  0.96 to 1.17  LOST
tmpfs mkdir+rmdir                               x1       1148     2038        - ns      1.78x  1.30 to 2.31
ext4  write a small file                        x1       1228    25465    41020 ns     20.56x  14.75 to 26.16
tmpfs write a small file                        x1       1178     1699        - ns      1.48x  1.20 to 1.68
ext4  append 4K+fsync                           x1     202350   239750   159950 ns      0.77x  0.72 to 0.85  LOST
ext4  write 4K+fdatasync                        x1      72485    48135    62735 ns      0.64x  0.61 to 0.79  LOST
ext4  create+write+fsync                        x1     204450   206850   175800 ns      0.87x  0.79 to 0.93  LOST
ext4  open+close                                x16      48.1     61.6     60.7 ns      1.26x  0.83 to 1.43
tmpfs open+close                                x16        49     87.8        - ns      1.55x  1.18 to 1.99
ext4  open+close, 5 deep                        x16      54.8     70.7       72 ns      1.26x  1.00 to 1.41
tmpfs open+close, 5 deep                        x16      52.7     89.7        - ns      1.50x  1.27 to 1.94
ext4  open+close, one file for all              x16       193      249      480 ns      1.13x  1.06 to 1.52
tmpfs open+close, one file for all              x16       221      238        - ns      1.10x  0.97 to 1.33
ext4  stat                                      x16      49.8     19.2     22.2 ns      0.40x  0.28 to 0.66  LOST
tmpfs stat                                      x16      59.9     21.1        - ns      0.37x  0.22 to 0.53  LOST
ext4  stat, 5 deep                              x16      52.5     27.2     32.3 ns      0.54x  0.38 to 0.78  LOST
tmpfs stat, 5 deep                              x16      63.3     29.6        - ns      0.49x  0.30 to 0.66  LOST
ext4  stat, not there                           x16      12.5       12     12.8 ns      0.97x  0.90 to 1.02  LOST
tmpfs stat, not there                           x16      13.1     49.1        - ns      3.88x  3.21 to 4.03
ext4  fstat                                     x16      10.3     12.3     12.6 ns      1.19x  1.15 to 1.23
tmpfs fstat                                     x16      11.6     12.3        - ns      1.05x  1.03 to 1.08
ext4  read 4K, cached                           x16        15     13.6       15 ns      0.93x  0.75 to 0.99  LOST
tmpfs read 4K, cached                           x16      15.4       13        - ns      0.84x  0.67 to 0.97  LOST
ext4  write 4K over old                         x16      13.5     18.1     25.9 ns      1.33x  1.28 to 1.42
tmpfs write 4K over old                         x16      13.6     14.5        - ns      1.08x  0.92 to 1.11
ext4  read 100 bytes, cached                    x16       9.4     10.5     11.6 ns      1.14x  0.95 to 1.24
tmpfs read 100 bytes, cached                    x16      8.96     9.09        - ns      1.01x  0.88 to 1.16
ext4  append 100 bytes                          x16      15.7     21.5     30.1 ns      1.39x  0.74 to 1.53
tmpfs append 100 bytes                          x16      16.6     17.2        - ns      1.10x  0.80 to 1.20
ext4  append 4K                                 x16       103      112      108 ns      1.02x  0.78 to 1.94
tmpfs append 4K                                 x16      78.3     99.7        - ns      1.27x  1.08 to 1.92
ext4  create                                    x16      1083     4644     5140 ns      4.35x  3.31 to 4.91
tmpfs create                                    x16       266      519        - ns      2.35x  1.53 to 2.56
ext4  rename                                    x16      8239     1029      921 ns      0.11x  0.10 to 0.12  LOST
tmpfs rename                                    x16      3536      898        - ns      0.23x  0.22 to 0.33  LOST
ext4  delete                                    x16      5093     2929     8953 ns      0.60x  0.54 to 0.63  LOST
tmpfs delete                                    x16       137      558        - ns      3.67x  2.92 to 5.81
ext4  mkdir+rmdir                               x16      6122     4143    49940 ns      0.73x  0.62 to 0.77  LOST
tmpfs mkdir+rmdir                               x16       153     1232        - ns      7.87x  5.51 to 13.21
ext4  write a small file                        x16       879     7820     8471 ns      9.16x  7.90 to 11.56
tmpfs write a small file                        x16       120     1353        - ns     11.44x  7.92 to 13.78
ext4  append 4K+fsync                           x16     53030    62765    51365 ns      0.95x  0.86 to 1.12  LOST
ext4  write 4K+fdatasync                        x16     11275    15150    14450 ns      1.26x  1.21 to 1.38
ext4  create+write+fsync                        x16     56130    56055    52645 ns      0.97x  0.79 to 1.03  LOST
ext4  write a new file, 1 MB at a time, safe    x1       2250     2823     3396 MB/s    0.68x  0.07 to 0.69  LOST
tmpfs write a new file, 1 MB at a time, safe    x1       9132     6620        - MB/s    1.32x  0.97 to 1.73
ext4  read in order, cold                       x1       5300     9652     8906 MB/s    0.56x  0.53 to 0.57  LOST
ext4  read in order, cached                     x1      18465    30190    30930 MB/s    0.56x  0.48 to 0.70  LOST
tmpfs read in order, cached                     x1      14290    25410        - MB/s    0.57x  0.50 to 0.62  LOST
ext4  write in order over old, not safe yet     x1      20565    19175    29060 MB/s    0.71x  0.65 to 0.72  LOST
tmpfs write in order over old, not safe yet     x1      20405    15890        - MB/s    1.29x  1.06 to 1.43
ext4  read 4K anywhere, cached                  x1        676      477      525 ns      0.71x  0.67 to 0.76  LOST
tmpfs read 4K anywhere, cached                  x1        706      553        - ns      0.79x  0.73 to 0.92  LOST
ext4  read 4K anywhere, cold                    x1      37895    32945    35370 ns      0.85x  0.76 to 0.90  LOST
ext4  write 4K anywhere                         x1        622     1075      936 ns      1.54x  1.41 to 1.65
tmpfs write 4K anywhere                         x1        593      584        - ns      0.95x  0.83 to 1.05  LOST
ext4  read in order, cold                       x16      9806    12210    12265 MB/s    0.81x  0.63 to 1.36  LOST
ext4  read in order, cached                     x16     71975    79975    70505 MB/s    0.90x  0.81 to 1.08  LOST
tmpfs read in order, cached                     x16     76040    79590        - MB/s    0.86x  0.82 to 1.27  LOST
ext4  write in order over old, not safe yet     x16     15925    12345    17515 MB/s    0.91x  0.84 to 0.97  LOST
tmpfs write in order over old, not safe yet     x16     14890    12940        - MB/s    1.12x  1.09 to 1.36
ext4  read 4K anywhere, cached                  x16      66.6     58.5     88.1 ns      0.84x  0.79 to 0.96  LOST
tmpfs read 4K anywhere, cached                  x16        65     56.3        - ns      0.85x  0.78 to 1.08  LOST
ext4  read 4K anywhere, cold                    x16      6351     7316     7506 ns      1.05x  0.98 to 1.30
ext4  write 4K anywhere                         x16      1668     1927     2018 ns      1.13x  1.05 to 1.20
tmpfs write 4K anywhere                         x16      1756     1150        - ns      0.65x  0.57 to 0.73  LOST
ext4  create 100000 in one folder               x1       6534     8373     6729 ns      1.02x  1.00 to 1.26
tmpfs create 100000 in one folder               x1       3316     1730        - ns      0.51x  0.49 to 0.54  LOST
ext4  list 100000, cold                         x1       32.5     46.2       14 ms      0.45x  0.33 to 0.57  LOST
tmpfs list 100000, cold                         x1       10.9     24.9        - ms      2.32x  2.16 to 2.50
ext4  list 100000, again                        x1       1.32     13.4     3.45 ms      2.66x  2.01 to 3.86
tmpfs list 100000, again                        x1       10.3     24.4        - ms      2.26x  1.99 to 3.01
ext4  stat one of 100000                        x1       2598     4452    46675 ns      1.96x  1.13 to 2.37
tmpfs stat one of 100000                        x1       1208     1020        - ns      0.84x  0.74 to 1.01  LOST
ext4  stat one of 100000                        x16      1660      554    17470 ns      0.29x  0.14 to 0.53  LOST
tmpfs stat one of 100000                        x16       106     67.6        - ns      0.73x  0.50 to 0.79  LOST
ext4  delete 100000 from one folder             x1       4790     5564     9597 ns      1.19x  1.13 to 1.24
tmpfs delete 100000 from one folder             x1       2850     2504        - ns      0.84x  0.72 to 0.97  LOST
tmpfs read in order, first time                 x1      14515    26245        - MB/s    0.55x  0.53 to 0.60  LOST
tmpfs read in order, first time                 x16     68360    75860        - MB/s    0.90x  0.73 to 1.38  LOST
won 63, lost 47, rounds 4
```

## Kept

Each line is old against new, booted in turns on two machines. The factor is the new speed divided by the old one in the same turn: the middle, and the lowest and highest.

1. **Inodes come from the disk 128 KiB at a time.** `stat` in a folder of 100,000 with a cold cache read 4 KiB per inode, though its neighbors are wanted next. One of 100,000 with 16 processes 22x and 9.8x (7.0 to 50), with one 1.6x and 15x (1.3 to 18), creating them 3.6x and 1.6x (1.1 to 4.8), deleting them 4.8x and 1.3x (1.1 to 5.2).
2. **A listing in `tmpfs` goes on where it stopped.** It searched the folder from its first name for every 4 KiB of names. Now the open folder holds the name it goes on with. Listing 100,000: 96x and 28x (12 to 120).
3. **Reading ahead goes 2 MiB, not 512 KiB**, so eight requests are under way instead of two. Reading in order with a cold cache, one process: 1.34x and 1.32x (0.71 to 2.04).
4. **Pages the disk or a program fills completely aren't zeroed first.** Reading in order with a cold cache: 1.21x and 1.08x with one process (0.84 to 1.53), 1.15x and 1.17x with 16.
5. **Writing back starts in the background, at 10% of memory, and a writer helps from 20% on.** Those are Linux's limits. Before, a writer wrote everything back itself from 12.5% on, and waited. Writing 512 MiB in order over old data: 3.7x and 4.1x with one process, 3.8x and 3.7x with 16 (3.0 to 4.6). A part of that is only that the file now stays below the limit, as on Linux: how fast data reaches the disk is the row "write a new file, safe", which didn't change.
6. **The tree of dirty pages is marked once per write**, not once per page. It won nothing before change 5 and wins now: writing in order over old data 1.14x and 1.24x with one process (0.86 to 1.96), 1.12x and 1.18x with 16 (1.06 to 1.40).
7. **Renaming a file within its folder takes only that folder's lock.** Every rename took one lock for the whole system and sent all path walks back to their start, though only a folder that moves can lead a walk astray. With 16 processes in folders of their own: `tmpfs` 20.8x (18.6 to 24.2, one machine), ext4 7.6x (6.0 to 9.7, one machine). `test/programs/names.c` checks that names stay findable meanwhile.
8. **A path is copied 128 bytes at a time into a frame that isn't zeroed first.** Every call zeroed 4 KiB and copied up to 4 KiB for a name of a few bytes. With one process on `tmpfs`: `stat` 1.17x and 1.29x (1.03 to 1.79), of a name that isn't there 1.26x and 1.24x (1.09 to 1.90), `open` and `close` 1.10x and 1.18x (0.92 to 2.39).
9. **Each processor's count of a mount's users has a cache line of its own.** Eight of them shared one, and every `open` and `stat` changes it. It came with the new mounts. With 16 processes on `tmpfs`: `stat` 1.80x and 3.01x (1.57 to 3.84), `open` and `close` 1.83x and 2.92x (1.51 to 3.09).

## Shorter cache chains, one processor

With 100,000 files in both caches, a node chain used to average 24 entries and a name chain six. Each 64-byte line now holds one 16-byte lock and six heads where it held two locks and two heads. That triples the number of chains in the same 128 KiB for nodes and 512 KiB for names. More heads share a lock. The cost of that on several physical cores is still unmeasured.

These are small KVM runs against `476ad2b` on m64. One virtual processor, 1 GiB preallocated, a fresh 512 MiB disk in memory per boot (ext4 with 4 KiB blocks and 131,072 inodes). Six pairs per file system, alternating which kernel ran first. `fsbench KIND 1 8 1 f` ran the folder part alone. All eight processes shared the processor. The first two columns are median ns per operation. The factor is the median of the old time divided by the new time in each pair. The pinned host core lost two ticks on ext4 and one on tmpfs. The eight-processor comparison with Linux in [numbers.md](numbers.md) stands.

~~~text
                                      old      new     factor     range       faster
ext4  stat one of 100000 x1          4866.5   5037     0.92x   0.57 to 1.22    2/6
ext4  stat one of 100000 x8          2982.5   2323     1.23x   0.95 to 1.45    5/6
tmpfs stat one of 100000 x1          1518     1185.5   1.25x   0.52 to 1.44    5/6
tmpfs stat one of 100000 x8          1429.5   1158.5   1.21x   1.07 to 1.41    6/6
tmpfs create 100000 in one folder    3967     2431     1.61x   1.48 to 1.78    6/6
tmpfs delete 100000 from one folder  3523     2049.5   1.68x   1.50 to 1.86    6/6
~~~

The single-process ext4 result varied widely. Six more pairs with `fsbench ext4 3 8 1 f` reversed the starting order and gave each timed row 300 ms. This also lets the first process warm more of the cache before the eight start. With one process, `stat` went from 3256 to 2741.5 ns (1.21x, 1.06 to 1.26). With eight it went from 2387.5 to 1724 ns (1.43x, 1.10 to 1.52). Both won all six pairs. The cold listing was slower in five pairs (0.95x, 0.92 to 1.04), compared with 1.02x in the first run. One stolen tick.

Separate samples with `tools/profile.py` during the eight-process row put `node_get` at 21% before and 11% after on ext4 (124 and 126 samples), and `name_find` at 51% and 34% on tmpfs (135 and 128 samples). On ext4, looking through the entries of a directory block in `block_look` still took 17% of samples.

The new lookup does more arithmetic to find a head. In small directories there are few links to skip. In five ext4 pairs at 50 ms per row, one process opening and closing the same file scored 0.76x and `stat` 0.86x. In five more at 100 ms with the starting order reversed they scored 0.99x and 1.01x. With two processes, opening the same file and `stat` five deep both ran slower in eight of the ten pairs (each 0.93x overall). Looking up an absent name with two processes scored 0.96x then 0.90x. These are below the margin for calling a change over both runs. Two stolen ticks across the ten pairs.

## Listing a cold directory and clearing a stat result

Six more ext4 pairs on the same one-processor setup compared `f49f56c` with `476ad2b`. With two processes, opening and closing the same file was slower in five pairs (0.93x), but `stat` five deep split three to three (1.01x). The first listing after remount was slower in five pairs (0.94x). The two sets of runs lost one host tick each.

The profiles and trials below use `f49f56c` as the baseline. Samples came from separate boots. The trials used `fsbench ext4 1 2 1 s` for small files and `fsbench ext4 1 8 1 f` for the directory. Each change ran alone first.

- Splitting the hash before wrapping the line number saved one multiply in `name_find`. It gave 1.00x on opening the same file and 1.06x on `stat` five deep with two processes. Left out.
- On `stat` five deep, `memset` took 15% of 158 samples with two processes. Clearing just the 144 bytes copied to the caller, including padding, won all six pairs for plain `stat` with one process (1.17x) and two (1.12x). With two processes, `fstat` won all six (1.19x). No stolen ticks across the six rounds of three boots.
- `block_look` searches for a single name. It took 12% of 277 samples for one process looking up one of 100,000 files and 2% of 301 for the eight that followed, with 600 ms per timed row. A listing uses a different path. It waited for one directory block at a time. Reading up to 128 KiB on a miss, limited to the written extent and the size of the directory, took the first listing from 88.63 to 6.67 ms (13.61x, 11.56 to 15.73, six of six, two stolen ticks). Each block still passes the same owner and checksum checks before use.

With both changes together, six rounds used all six boot orders of three kernels. Same setup, plus `fsbench tmpfs 1 8 1 f`. Two stolen ticks in 54 boots. Times are medians. Each factor compares the new kernel to the given revision within each round, then takes the median. All workers shared one virtual processor. This leaves the Linux comparison unchanged.

~~~text
                                       476ad2b   f49f56c    both     vs 476ad2b   vs f49f56c
ext4  list 100000, cold x1               89.76     91.48   6.647 ms     13.65x       13.85x
ext4  list 100000, again x1               2.662     2.562  2.480 ms      1.08x        1.04x
ext4  stat one of 100000 x8            2687      2207.5  2075.5  ns      1.28x        1.06x
tmpfs stat one of 100000 x8            1355      1083    1042.5  ns      1.31x        1.01x
~~~

The first ext4 listing won all six rounds (12.38 to 16.87x against `f49f56c`). The eight-process ext4 lookup still beat `476ad2b` in all six (1.04 to 1.58x). On tmpfs, creating and deleting 100,000 files still won all six against `476ad2b`. Listing them again ran at 0.92x against `f49f56c` (0.68 to 1.23).

For small files on ext4, two more batches of six rounds used 200 ms per timed row. The first repeated the three kernels in reverse order. The second compared `f49f56c`, the directory change alone, both changes, and both plus skipping the clear of a path copy on `O_CREAT`. Across the 18 pairs of `f49f56c` and both changes, each kernel lost one host tick.

~~~text
two processes                        f49f56c     both    factor     range       faster
open+close, one file for all           480.05   458.3 ns  1.02x   0.92 to 1.41   13/18
stat                                   358.85   314.3 ns  1.12x   0.98 to 1.46   17/18
stat, 5 deep                           538.8    488.1 ns  1.11x   0.81 to 1.58   15/18
stat, not there                        208.3    209.25 ns 1.02x   0.84 to 1.22   10/18
fstat                                  245.25   211.3 ns  1.19x   0.84 to 1.34   17/18
create                                5251.5   5666   ns  0.93x   0.71 to 1.23    4/18
rename                                5137     5301.5 ns  0.98x   0.75 to 1.24    8/18
write a small file                    1811.5   1829   ns  0.95x   0.71 to 1.27    7/18
~~~

Opening the same file remains unresolved. In the 12 pairs against `476ad2b`, two processes scored 0.97x on that row and 1.02x on `stat` five deep. Writing a small file scored 0.90x against `f49f56c` in the first 12 pairs and 1.06x in the last six. Skipping the extra clear on `O_CREAT` gave 0.96x in those last six compared with keeping it, three pairs each way. That variant also lost all six repeat listings on tmpfs against `f49f56c` (0.80x). Left out.

## Creating files on tmpfs

Each memory file gets a new number from one counter on its file system. Its names hold the node directly, including when several names link to the same file. There is no other copy to load by number. Creating one used to search the table of nodes twice, once before allocating a node and once after. The last reference had to search the chain again to remove it. Memory files now stay out of that table. The last reference still marks the node dead, drops its pages and retires it for readers that may still see it.

On m64, `fsbench tmpfs 1 8 1 f` ran with one KVM processor and 1 GiB preallocated. Six rounds in all six orders compared `c884537`, `f49f56c` and `b51a60b`. Creating 100,000 files in one directory took 3045, 1948.5 and 1997.5 ns each. Separate samples up to the first row, which also include boot, put 169 of 585 samples on `b51a60b` in `node_get`, 74 in `name_find` and 13 in `object_new`. With the change, those counts were 0, 66 and 20 of 407. These runs have no matching Linux measurements.

The next 12 pairs alternated which kernel ran first, reversing the first pair after six. Another eight rounds rotated in `f49f56c` and a second copy of `b51a60b`. Times are medians. Factors are the median of the ratios within each pair, using just the first copy of `b51a60b` as the baseline. No stolen ticks in these 20 pairs.

~~~text
                                       b51a60b      new    factor     range       faster
create 100000 in one folder x1            2097     1477 ns  1.44x   1.26 to 1.68   20/20
list 100000, cold x1                    10.405   11.185 ms  0.97x   0.80 to 1.26    8/20
list 100000, again x1                   10.155   10.400 ms  0.96x   0.78 to 1.20    7/20
stat one of 100000 x1                     1109     1110 ns  1.00x   0.90 to 1.19   10/20
stat one of 100000 x8                     1048     1061 ns  0.99x   0.83 to 1.09   10/20
delete 100000 from one folder x1          1967   1302.5 ns  1.53x   1.28 to 1.68   20/20
~~~

Between the identical kernels, creating scored 0.97x, listing again 0.97x and deleting 0.96x. Against `f49f56c` the new kernel scored 1.43x, 1.00x and 1.58x on those rows. The whole folder run against `b51a60b` took 0.918 to 0.780 seconds of wall time and 0.882 to 0.747 seconds of CPU time, with peak QEMU memory at 1068 MiB for both.

For small directories, 18 pairs used `fsbench tmpfs 1 2 1 s`, with one stolen tick. Creating scored 1.09x with both one and two processes. Making and removing a directory scored 1.05x and 1.11x. Renaming with two processes scored 0.83x in the first six pairs and 1.00x across all 18. Here are all the small file rows that lost with either number of processes. The last six rounds included a second copy of the baseline, which scored 0.92x on both rename rows against the first copy.

~~~text
                                      x1       x2
open+close                         0.992x   0.982x
open+close, 5 deep                 0.970x   1.053x
stat                               1.002x   0.980x
stat, not there                    0.996x   0.987x
read 4K, cached                    1.012x   0.971x
write 4K over old                  1.029x   0.986x
read 100 bytes, cached             0.994x   0.979x
append 100 bytes                   1.036x   0.992x
append 4K                          1.005x   0.969x
rename                             0.973x   0.999x
~~~

The shared code also ran on ext4 in 12 pairs of `fsbench ext4 1 8 1 f` with fresh 512 MiB disks and no stolen ticks. Creating scored 1.007x and deleting 0.997x. Looking up one file scored 1.011x with one process and 0.973x with eight. The first listing lost nine pairs (0.95x, 0.82 to 1.21), the repeat listing seven (0.98x, 0.78 to 1.15). All processes shared one virtual processor throughout the timings.

## Tried and undone

- **`tmpfs` names in a tree by number** instead of a list. Listing 100,000 names won as much as with change 2, but `mkdir` and `rmdir` lost 30 to 48% on both machines, surely: an empty folder built and dropped levels of the tree each time.
- **Requests offered in batches with one ring of the bell.** The profile put 23% of a cold read into ringing, which leaves the virtual machine. But reading in order lost 16 and 26%, and no row won: the first request waited until the last was ready, and the disk had nothing to do meanwhile. The device already says when it needn't be rung.
- **Marking the tree of dirty pages once per write** instead of once per page, before change 5: 1.03x and 1.05x, inside the noise, because the writer slept most of the time. It became change 6.
- **One count of files open for writing for each file system**, which remounting read-only needs. Writing small files with 16 processes lost 15 and 27%. The count is next to the one of change 9 now.
