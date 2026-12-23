#!/bin/sh
# A disk goes back and forth between Linux and bernel, see test/programs/exchange.c. What one leaves the other must
# find, and e2fsck must find nothing to repair in between. Needs out/vmlinuz. Arguments: how often it changes hands.
cd "$(dirname "$0")/.."
turns=${1:-4}
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
[ -r out/vmlinuz ] || { echo "FAIL exchange needs out/vmlinuz"; exit 1; }
one() { # NAME, options for mkfs.ext4
  name=$1; shift; disk=$work/$name; log=$work/$name.log; was=; turn=0
  truncate -s 768M "$disk"; mkfs.ext4 -q -b 4096 -N 100000 "$@" "$disk" || { echo "FAIL exchange, $name: mkfs"; return 1; }
  [ "$name" != tea ] || tune2fs -E hash_alg=tea "$disk" > /dev/null
  while [ $turn -lt "$turns" ]; do
    what=change; [ $turn = 0 ] && what=make
    if [ $((turn % 2)) = 0 ]; then who=Linux; DISK=$disk ARCHIVE=out/programs.cpio CPUS=2 MEM=1G timeout ${LIMIT:-400} tools/linux.sh exchange -- $what $((turn + 1)) < /dev/null > "$log" 2>&1
    else who=bernel; DISK=$disk ARCHIVE=out/programs.cpio CPUS=2 MEM=1G timeout ${LIMIT:-400} tools/run.sh init=/exchange -- $what $((turn + 1)) < /dev/null > "$log" 2>&1; fi
    # A slow disk is no wrong answer.
    [ $? != 124 ] || { echo "FAIL exchange, $name: turn $turn, $who took longer than ${LIMIT:-400} seconds"; return 1; }
    found=$(tr -d '\r' < "$log" | sed -n '/^found$/,/^found .*names/p' | sed 's/^found//' | sort); left=$(tr -d '\r' < "$log" | sed -n '/^left$/,/^left .*names/p' | sed 's/^left//' | sort)
    if ! grep -q 'exchange done, wrong: 0' "$log" || { [ $turn != 0 ] && [ "$found" != "$was" ]; }; then
      echo "FAIL exchange, $name: turn $turn, $who found something else or failed"; echo "$was" > "$work/$name.a"; echo "$found" > "$work/$name.b"; diff "$work/$name.a" "$work/$name.b" | head -10; grep -aE 'WRONG|panic|  at ' "$log" | head -8; return 1
    fi
    if ! e2fsck -fn "$disk" > "$log.fsck" 2>&1; then echo "FAIL exchange, $name: e2fsck after turn $turn, $who"; head -12 "$log.fsck"; return 1; fi
    was=$left; turn=$((turn + 1))
  done
  echo "ok   exchange, $name: $turns turns, $(echo "$left" | grep "names, .*" | grep -v : | head -1 | sed "s/^ *//")"
}
one plain & one nosums -O ^metadata_csum & one tea & one old -O ^metadata_csum,^64bit,^flex_bg,uninit_bg -I 128 & one noindex -O ^dir_index &
wait
