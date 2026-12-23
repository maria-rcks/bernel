#!/bin/sh
# Runs inside bernel and Linux with busybox; both must print the same.
echo "hello from a shell, $0 $1 $2, $# arguments"
i=0; while [ $i -lt 5 ]; do i=$((i + 1)); done; echo "counted to $i"
echo one two three | tr ' ' '\n' | sort -r | head -n 2
x=$(echo inner | sed 's/i/I/'); echo "substitution $x"
false || echo "or"; true && echo "and"
(exit 3); echo "status $?"
f() { local n=$1; [ $n -le 1 ] && echo 1 || echo $((n * $(f $((n - 1))))); }; f 6
seq 1 2000 | awk '{ s += $1 } END { print "sum", s }'
seq 1 50000 | md5sum
for w in a b c; do echo $w; done | while read l; do echo "[$l]"; done
sleep 0.05 < "$0" & wait $!; echo "background $?"
trap 'echo trapped' USR1; kill -USR1 $$; echo "after the trap"
sh -c 'kill -9 $$'; echo "killed $?"
cat "$0" | wc -l
yes | head -n 3 | uniq -c
head -c 9 "$0"; echo
test -f "$0" && echo "found itself"
nothing_like_it 2>&1; echo "status $?"
echo "the end"
# Linux drops what the serial port still holds when its first program ends.
sleep 0.2
