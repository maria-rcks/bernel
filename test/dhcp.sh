#!/bin/sh
# A machine without an address asks for one: busybox's DHCP client on bernel, its server on Linux, on one cable. CARD=e1000e gives bernel that card. Then `ip`
# on bernel shows and changes what came of it, and bytes go to and fro. Needs a static busybox and out/vmlinuz.
cd "$(dirname "$0")/.."
dir=$(mktemp -d); trap 'rm -rf "$dir"' EXIT; [ -z "$KEEP" ] || { dir=$KEEP; mkdir -p "$dir"; trap - EXIT; }
r=$dir/root; mkdir -p "$r/bin" "$r/etc" "$r/tmp" "$r/dev" "$r/proc" "$r/var/lib/misc"; cp "$(command -v busybox)" "$r/bin/busybox"
for n in sh ip udhcpc udhcpd sleep echo cat ping nc grep sed mount ifconfig route poweroff head; do ln -s busybox "$r/bin/$n"; done
cat > "$r/etc/udhcpd.conf" <<'C'
start 10.9.0.77
end 10.9.0.77
interface eth0
option subnet 255.255.255.0
option router 10.9.0.1
option lease 3600
C
cat > "$r/server" <<'S'
#!/bin/sh
export PATH=/bin; mount -t proc proc /proc; ip link set lo up; ip addr add 10.9.0.1/24 dev eth0; ip link set eth0 up; : > /var/lib/misc/udhcpd.leases
udhcpd -S /etc/udhcpd.conf; echo "serves"; echo "hello over there" | nc -l -p 99 > /tmp/got; echo "server got: $(cat /tmp/got)"; nc -l -p 98 > /dev/null; echo "served"; sleep 0.3
S
cat > "$r/given" <<'S'
#!/bin/sh
# What udhcpc calls with what it was given.
[ "$1" = bound ] || exit 0
ip addr add $ip/$mask dev $interface; ip route add default via $router dev $interface; echo "given $ip/$mask by $serverid, router $router, for $lease s"
S
cat > "$r/client" <<'S'
#!/bin/sh
export PATH=/bin; mount -t proc proc /proc; ip link set eth0 up; ip -o addr show dev eth0 | grep -c 'inet '
udhcpc -i eth0 -n -q -t 10 -T 1 -s /given 2>&1 | grep given
ip -o -4 addr show dev eth0 | sed 's/  */ /g; s/\\.*//'; ip route | sed 's/ *$//'; ping -c 1 -W 2 10.9.0.1 | grep -c 'bytes from 10.9.0.1'
echo "it is me" | nc 10.9.0.1 99; ip route get 8.8.8.8 | head -1 | sed 's/ uid.*//; s/ *$//'; ip neigh | sed 's/ [A-Z]*$//; s/ ref.*//'
ip route del default; ip route | sed 's/ *$//'; ip addr del 10.9.0.77/24 dev eth0; ip addr show dev eth0 | grep -c 'inet '; ip route; ip addr add 10.9.0.5/24 dev eth0; sleep 1; echo | nc 10.9.0.1 98; echo "the end"; sleep 0.2
S
chmod +x "$r/server" "$r/given" "$r/client"
(cd "$r" && find . -mindepth 1 | sed 's/^..//' | cpio --quiet -o -H newc) > "$dir/a.cpio"
export ARCHIVE=$dir/a.cpio CPUS=2 MEM=512M
end() { tr -d '\r' < "$1" | grep -avE '^\[|^  0x|^  free|^bernel$|^$'; }
one() { # the client's kernel, port
  card="-netdev socket,id=net,%s=127.0.0.1:$2 -device %s,netdev=net,mac=52:54:00:00:00:0%s"
  QEMU_MORE=$(printf -- "$card" listen virtio-net-pci 1) timeout 90 tools/linux.sh server net.ifnames=0 < /dev/null > "$dir/$1.s" 2>&1 &
  # On a busy host Linux takes a while, and the client only asks ten times.
  for _ in $(seq 400); do grep -qa serves "$dir/$1.s" && break; sleep 0.1; done
  m=$(printf -- "$card" connect "$([ "$1" = bernel ] && echo "${CARD:-virtio-net-pci}" || echo virtio-net-pci)" 2)
  if [ "$1" = bernel ]; then QEMU_MORE=$m timeout 35 tools/run.sh settle init=/client < /dev/null > "$dir/$1.c" 2>&1; else QEMU_MORE=$m timeout 35 tools/linux.sh client net.ifnames=0 < /dev/null > "$dir/$1.c" 2>&1; fi
  wait; end "$dir/$1.c" > "$dir/$1.out"; end "$dir/$1.s" | grep -a "got\|served" >> "$dir/$1.out"
}
p=$((44000 + $$ % 5000 * 2)); one bernel $p & one linux $((p + 1)) & wait
if grep -q "given 10.9.0.77" "$dir/linux.out" && grep -q served "$dir/linux.out" && diff "$dir/bernel.out" "$dir/linux.out" > "$dir/diff" && ! grep -qa 'panic\|not given back' "$dir/bernel.c"; then echo "ok   an address by DHCP, and ip, the same as on Linux ($(wc -l < "$dir/bernel.out") lines)"
else echo "FAIL DHCP and ip"; head -40 "$dir/diff"; grep -a 'panic\|not given back\|asleep' "$dir/bernel.c" | head -5; exit 1; fi
