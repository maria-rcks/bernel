#!/bin/bash
# Partition tables, right and broken. Linux and bernel look at each and must find the same partitions in the same places,
# but for what is said below. Then test/programs/fuzzdisk.c breaks tables at random and writes to the start, the end and
# past the end of every partition it gets: all that must be found where it belongs, and nothing else may have changed.
# Needs out/vmlinuz and a static busybox. Usage: test/tables.sh [seconds of random tables] [seed]
cd "$(dirname "$0")/.."
seconds=${1:-10} seed=${2:-$(date +%s)} w=$(mktemp -d /dev/shm/tables.XXXXXX); trap 'rm -rf "$w"' EXIT
mkdir -p "$w/r/bin" "$w/o" "$w/f"; cp "$(command -v busybox)" "$w/r/bin/busybox"
cat > "$w/r/look" <<'S'
#!/bin/busybox sh
b=/bin/busybox; $b mkdir -p /dev /proc; $b mount -t devtmpfs dev /dev 2>/dev/null; $b mount -t proc proc /proc 2>/dev/null
# The number, the size in KiB, the name, and what is in the first sector. That stops at 15, like bernel.
$b grep vda /proc/partitions | while read major minor size name; do
  [ $minor -gt 15 ] || [ $major != 254 -a $major != 253 ] || echo "LOOK $minor $size $name $([ $size -lt 4 ] || $b dd if=/dev/$name bs=12 count=1 2>/dev/null | $b tr -dc 'a-z0-9 ')"; done
echo "script done"
S
chmod +x "$w/r/look"; (cd "$w/r" && find . -mindepth 1 | sed 's/^..//' | cpio --quiet -o -H newc) > "$w/a.cpio"
python3 -I test/tables.py "$w/d" > "$w/names"
one() {
  local o=$w/o/$1; cp "$w/d/$1" "$o.disk"; export DISK=$o.disk ARCHIVE=$w/a.cpio CPUS=1 MEM=512M
  timeout 40 tools/run.sh init=/look < /dev/null 2>&1 | tr -d '\r' > "$o.b"; timeout 60 tools/linux.sh look < /dev/null 2>&1 | tr -d '\r' > "$o.l"; rm "$o.disk"
  for k in b l; do grep -a '^LOOK' "$o.$k" > "$o.$k.t"; done
  case $1 in
    # Linux stops at a first table that is broken, takes entries of one size only, and asks the disk how long its blocks are.
    gpt-first-bad|gpt-256|gpt-4k) [ "$(wc -l < "$o.b.t")" -gt 2 ] && [ "$(wc -l < "$o.l.t")" = 1 ];;
    *) cmp -s "$o.b.t" "$o.l.t";;
  esac && grep -q 'script done' "$o.b" && grep -q 'script done' "$o.l" || { echo "FAIL the table $1"; diff "$o.b.t" "$o.l.t" | head -8; tail -3 "$o.b"; }
}
n=0; for t in $(cat "$w/names"); do one "$t" > "$w/o/$t.r" & n=$((n + 1)); [ $((n % 12)) = 0 ] && wait; done; wait
cat "$w"/o/*.r > "$w/bad"; if [ -s "$w/bad" ]; then cat "$w/bad"; else echo "ok   $n partition tables, the same as on Linux"; fi
mkdir "$w/p"; musl-gcc -static -O2 -w -o "$w/p/fuzzdisk" test/programs/fuzzdisk.c || exit 1; (cd "$w/p" && ls | cpio --quiet -o -H newc) > "$w/p.cpio"
for k in 1 2 3; do truncate -s 16M "$w/f/$k"; (DISK=$w/f/$k ARCHIVE=$w/p.cpio CPUS=2 MEM=512M timeout $((seconds + 25)) tools/run.sh init=/fuzzdisk -- "$seconds" $((seed + k)) 0 -1 table < /dev/null > "$w/f/$k.log" 2>&1; echo "exit $?" >> "$w/f/$k.log") & done; wait
for k in 1 2 3; do if grep -q '^exit 33' "$w/f/$k.log"; then echo "ok   broken tables: $(grep -a '^rounds' "$w/f/$k.log" | tr -d '\r' | sed 's/mounted/partitions written to/')"
  else echo "FAIL broken tables, seed $((seed + k)), $(grep -a '^round' "$w/f/$k.log" | tail -1 | tr -d '\r')"; grep -avE '^round| to 0x|broken|only the first' "$w/f/$k.log" | tail -12; touch "$w/bad.fuzz"; fi; done
[ ! -s "$w/bad" ] && [ ! -e "$w/bad.fuzz" ]
