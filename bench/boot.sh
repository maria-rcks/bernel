#!/bin/sh
echo FIRST-MARK
i=0; while [ $i -lt 200 ]; do i=$((i + 1)); done
for n in 1 2 3 4 5 6 7 8 9 10; do echo $n | sed 's/$/!/' | tr '!' '?' > /last; done
seq 1 5000 | sort -rn | awk '{ s += $1 } END { print s }' | md5sum
ls /bin | wc -l
/free
echo LAST-MARK
sleep 1
