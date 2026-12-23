#!/bin/sh
# Two virtual machines on one cable, bernel and Linux in every combination, see test/programs/wire.c. Needs out/vmlinuz.
# The cable is a socket between two QEMUs, which computes no checksums and cuts no packets, so all of that is ours.
# Usage: test/wire.sh [bernel's extra options, like net=rough]
#        test/wire.sh hostile: bernel damages every frame it gets, and Linux at the other end keeps it busy
cd "$(dirname "$0")/.."
export ARCHIVE=out/programs.cpio CPUS=${CPUS:-2} MEM=512M
dir=$(mktemp -d); trap 'rm -rf "$dir"' EXIT; bad=0
[ -z "$KEEP" ] || { dir=$KEEP; mkdir -p "$dir"; trap - EXIT; }
[ -r out/vmlinuz ] || { echo "FAIL wire: no out/vmlinuz"; exit 1; }
boot() { # KERNEL, which end, role, own, other
  card="-netdev socket,id=net,$2=127.0.0.1:$port -device virtio-net-pci,netdev=net,mac=52:54:00:00:00:0$6"
  if [ "$1" = bernel ]; then QEMU_MORE=$card timeout 100 tools/run.sh settle $more init=/wire -- "$3" "$4" "$5"
  else QEMU_MORE=$card timeout 100 tools/linux.sh wire net.ifnames=0 -- "$3" "$4" "$5"; fi 2>&1 < /dev/null | tr -d '\r'
}
more=$*
one() { # SERVER ASKER PORT
  port=$3; name="$1 serves $2"; log=$dir/$3
  boot "$1" listen serve 10.9.0.1 10.9.0.2 1 > "$log.s" & sleep 1
  boot "$2" connect ask 10.9.0.2 10.9.0.1 2 > "$log.a"; wait
  grep -avE '^\[|^  0x|^  free|^bernel$|^$|^\(lost' "$log.a" > "$log.o"
  cat > "$log.w" <<W
datagrams, wrong: 0
nobody there: -1 Connection refused
nobody listens: -1 Connection refused
from 10.9.0.2
a stream both ways, wrong: 0
eight of them, wrong: 0
short ones, wrong: 0
wire done
W
  if sed 's/ *$//' "$log.o" | diff - "$log.w" > "$log.d" && grep -qa '^served' "$log.s" && ! grep -qa 'panic\|WRONG\|not given back\|terminating' "$log.s" "$log.a"; then echo "ok   wire: $name"
  else echo "FAIL wire: $name"; head -20 "$log.d"; grep -qa '^served' "$log.s" || { echo "the server didn't end:"; tail -5 "$log.s"; }; grep -a -A12 'panic\|WRONG\|not given back\|terminating' "$log.s" "$log.a" | head -30; return 1; fi
}
# Four ports for each run, so two at a time don't meet.
p=$((20000 + $$ % 10000 * 4))
if [ "$1" = hostile ]; then
  port=$((p + 3)); more=net=hostile
  boot Linux listen serve 10.9.0.1 10.9.0.2 1 > "$dir/s" & sleep 1
  boot bernel connect bother 10.9.0.2 10.9.0.1 2 > "$dir/a"
  pkill -f "127.0.0.1:$port"; wait
  if grep -qa 'still here' "$dir/a" && grep -qa 'all ok' "$dir/a"; then echo "ok   wire: damaged frames"; exit 0; fi
  echo "FAIL wire: damaged frames"; grep -a -A14 'panic\|not given back' "$dir/a" | head -30; tail -3 "$dir/a"; exit 1
fi
one Linux bernel $p & a=$!; one bernel Linux $((p + 1)) & b=$!; one bernel bernel $((p + 2)) & c=$!
for j in $a $b $c; do wait $j || bad=1; done
exit $bad
