#!/bin/sh
# Two virtual machines on one cable, bernel and Linux in every combination, see test/programs/wire.c. Needs out/vmlinuz.
# The cable is a socket between two QEMUs, which computes no checksums and cuts no packets, so all of that is ours.
# Usage: test/wire.sh [bernel's extra options, like net=rough]
#        CARD=e1000e test/wire.sh: bernel has that card of QEMU's
#        MTU=1280 test/wire.sh: the longest packet, as in a tunnel. Whatever it is, no frame on the cable may be longer
#        test/wire.sh narrow: a router at the other end passes on no packet over 1280 bytes, and says so
#        test/wire.sh hole: the way from bernel swallows packets over 1280 bytes, and nobody says so
#        test/wire.sh forged: somebody claims that packets were too long for the way, and bernel believes only so much of it
#        test/wire.sh pulled: the cable is pulled out of bernel's card for two seconds, and segments are as long after that as before
#        test/wire.sh hostile: bernel damages every frame it gets, and Linux at the other end keeps it busy
cd "$(dirname "$0")/.."
export ARCHIVE=out/programs.cpio CPUS=${CPUS:-2} MEM=512M
dir=$(mktemp -d); trap 'rm -rf "$dir"' EXIT; bad=0
[ -z "$KEEP" ] || { dir=$KEEP; mkdir -p "$dir"; trap - EXIT; }
[ -r out/vmlinuz ] || { echo "FAIL wire: no out/vmlinuz"; exit 1; }
boot() { # KERNEL, which end, role, own, other
  card="-netdev socket,id=net,$2=127.0.0.1:$port -device $([ "$1" = bernel ] && echo "${CARD:-virtio-net-pci}" || echo virtio-net-pci),netdev=net,mac=52:54:00:00:00:0$6"
  if [ "$1" = bernel ]; then QEMU_MORE="$card $keys ${dump:+-object filter-dump,id=d,netdev=net,file=$dump.$2}" timeout 100 tools/run.sh settle $more init=/wire -- "$3" "$4" "$5" 0 ${MTU:-}
  else QEMU_MORE=$card timeout 100 tools/linux.sh wire net.ifnames=0 -- "$3" "$4" "$5" 0 ${MTU:-}; fi 2>&1 < /dev/null | sed -u 's/\r//g'
}
more=$*
# How many frames in these recordings are longer than the network takes.
long() { python3 -I -c 'import struct, sys
n = 0
for p in sys.argv[2:]:
    d = open(p, "rb").read(); at = 24
    while at + 16 <= len(d): kept, size = struct.unpack_from("<II", d, at + 8); at += 16 + kept; n += size > int(sys.argv[1]) + 14
print(n)' ${MTU:-1500} "$@"; }
# On a busy host Linux takes a while to start, and who asks only tries for half a minute.
serves() { for _ in $(seq 400); do grep -qa serves "$1" && return; sleep 0.1; done; }
one() { # SERVER ASKER PORT
  port=$3; name="$1 serves $2${CARD:+, $CARD}"; log=$dir/$3; dump=$dir/$3.pcap
  boot "$1" listen serve 10.9.0.1 10.9.0.2 1 > "$log.s" & serves "$log.s"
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
  n=$(long "$dump".*); [ "$n" = 0 ] || { echo "FAIL wire: $name: $n frames too long"; return 1; }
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
if [ "$1" = narrow ]; then
  port=$((p + 3)); more=; dump=$dir/n.pcap
  boot Linux listen narrow 10.9.0.1 10.9.0.2 1 > "$dir/s" & serves "$dir/s"; boot bernel connect ask 10.9.0.2 10.9.0.1 2 > "$dir/a"; pkill -f "127.0.0.1:$port"; wait
  # Frames of TCP that bernel sent more than half a second after the first word of the router, and how many were longer.
  r=$(python3 -I -c 'import struct, sys
d = open(sys.argv[1], "rb").read(); at = 24; said = None; later = long = 0
while at + 16 <= len(d):
    s, u, kept, size = struct.unpack_from("<IIII", d, at); f = d[at + 16:at + 16 + kept]; at += 16 + kept; t = s + u / 1e6
    if len(f) > 36 and f[12:14] == b"\x08\0" and f[23] == 1 and f[34:36] == b"\x03\x04" and said is None: said = t
    if said and t > said + .5 and f[11] == 2 and f[12:14] == b"\x08\0" and f[23] == 6: later += 1; long += size > 1294
print("said" if said else "never", "enough" if later > 200 else later, long)' "$dump.connect")
  if [ "$r" = "said enough 0" ] && [ "$(grep -ac 'wrong: 0' "$dir/a")" = 4 ] && grep -qa 'all ok' "$dir/a"; then echo "ok   wire: a router passes on only 1280 bytes, ${CARD:-virtio-net-pci}"; exit 0; fi
  echo "FAIL wire: a router passes on only 1280 bytes, ${CARD:-virtio-net-pci}: $r"; grep -av '  0x' "$dir/a" | tail -12; exit 1
fi
if [ "$1" = hole ]; then
  port=$((p + 3)); more=net=hole; dump=$dir/h.pcap
  boot Linux listen serve 10.9.0.1 10.9.0.2 1 > "$dir/s" & serves "$dir/s"; boot bernel connect ask 10.9.0.2 10.9.0.1 2 > "$dir/a"; pkill -f "127.0.0.1:$port"; wait
  # Short streams fit into the sender's own buffer, so whether they arrived only the other end knows.
  if [ "$(grep -ac 'wrong: 0' "$dir/a")" = 4 ] && grep -qa 'all ok' "$dir/a" && grep -qa '^served' "$dir/s" && ! grep -qa WRONG "$dir/s"; then echo "ok   wire: a way that swallows long packets, ${CARD:-virtio-net-pci}"; exit 0; fi
  echo "FAIL wire: a way that swallows long packets, ${CARD:-virtio-net-pci}"; grep -av '  0x' "$dir/a" | tail -12; grep -a WRONG "$dir/s"; exit 1
fi
if [ "$1" = forged ]; then
  port=$((p + 3)); more=
  boot Linux listen forger 10.9.0.1 10.9.0.2 1 > "$dir/s" & serves "$dir/s"; boot bernel connect forged 10.9.0.2 10.9.0.1 2 > "$dir/a"; pkill -f "127.0.0.1:$port"; wait
  grep -aE '^(at first|about|once more|1200 bytes)' "$dir/a" > "$dir/o"
  cat > "$dir/w" <<W
at first: 1472
about a port that isn't ours: 1472
about a stream, at a guessed position: 1472
about our datagrams: 1252
once more, without a length: 1252
1200 bytes come back: 1200
W
  if diff "$dir/o" "$dir/w" > "$dir/d" && grep -qa 'all ok' "$dir/a"; then echo "ok   wire: a forged word about the way, ${CARD:-virtio-net-pci}"; exit 0; fi
  echo "FAIL wire: a forged word about the way, ${CARD:-virtio-net-pci}"; cat "$dir/d"; grep -av '  0x' "$dir/a" | tail -8; exit 1
fi
if [ "$1" = pulled ]; then
  port=$((p + 3)); more=; dump=$dir/p.pcap; mkfifo "$dir/keys.in" "$dir/keys.out"
  boot Linux listen serve 10.9.0.1 10.9.0.2 1 > "$dir/s" & serves "$dir/s"
  keys="-monitor pipe:$dir/keys"; boot bernel connect pulled 10.9.0.2 10.9.0.1 2 > "$dir/a" & cat "$dir/keys.out" > /dev/null & exec 5> "$dir/keys.in"
  # In the middle of a stream, which goes on when the cable is back.
  for _ in $(seq 600); do grep -qa 'a stream begins' "$dir/a" && break; sleep 0.1; done; sleep 0.1
  echo 'set_link net off' >&5; sleep 2; echo 'set_link net on' >&5; exec 5>&-; wait
  grep -a '^cable' "$dir/a" | tr '\n' ' ' > "$dir/o"
  # Of the last 300 frames of TCP from bernel that carry much, most are whole ones.
  whole=$(python3 -I -c 'import struct, sys
d = open(sys.argv[1], "rb").read(); at = 24; sizes = []
while at + 16 <= len(d):
    kept, size = struct.unpack_from("<II", d, at + 8); f = d[at + 16:at + 16 + kept]; at += 16 + kept
    if len(f) > 36 and f[11] == 2 and f[12:14] == b"\x08\0" and f[23] == 6 and size > 1200: sizes.append(size)
print("whole" if sum(s > 1294 for s in sizes[-300:]) > 200 else "short", sum(s == 1294 for s in sizes))' "$dump.connect")
  if [ "$(cat "$dir/o")" = "cable in cable out cable in " ] && grep -qa 'a stream over that, wrong: 0' "$dir/a" && grep -qa 'all ok' "$dir/a" && ! grep -qa 'panic\|not given back' "$dir/a" && [ "${whole% *}" = whole ]; then echo "ok   wire: a cable pulled out and put back, ${CARD:-virtio-net-pci}"; exit 0; fi
  echo "FAIL wire: a cable pulled out and put back, ${CARD:-virtio-net-pci}: $whole"; grep -av '  0x' "$dir/a" | tail -12; exit 1
fi
one Linux bernel $p & a=$!; one bernel Linux $((p + 1)) & b=$!; one bernel bernel $((p + 2)) & c=$!
for j in $a $b $c; do wait $j || bad=1; done
exit $bad
