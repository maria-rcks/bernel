#!/bin/sh
# Takes what the test programs must print from Linux, and puts it in test/expected. Needs out/vmlinuz and
# out/programs.cpio. Runs each program three times and refuses one that doesn't always print the same.
# Usage: tools/expect.sh [name...]. Look at the difference before keeping it.
set -eu
cd "$(dirname "$0")/.."
export ARCHIVE=out/programs.cpio
. test/same.sh
dir=$(mktemp -d)
mkdir -p test/expected
[ $# -gt 0 ] || set -- $SAME
[ -r out/vmlinuz ] && [ -r out/programs.cpio ] || { echo "out/vmlinuz and out/programs.cpio must be there"; exit 1; }
# A few at a time, because on a crowded machine even Linux is late.
n=0
for p in "$@"; do n=$((n + 1)); [ $((n % 3)) != 0 ] || wait; for i in 1 2 3; do (run_linux "$p" > "$dir/$p.$i" 2>&1 < /dev/null; echo $? > "$dir/$p.$i.exit") & done; done
wait
bad=0
for p in "$@"; do
  for i in 1 2 3; do clean "$dir/$p.$i" > "$dir/$p.$i.clean"; done
  # A run that didn't end well says nothing about Linux.
  if [ "$(cat "$dir/$p".[123].exit | tr -d "\n")" != 000 ] || grep -qa "^qemu\|^WRONG" "$dir/$p".[123]; then echo "$p: Linux didn't run it well"; tail -3 "$dir/$p.1"; bad=1; continue; fi
  if [ -s "$dir/$p.1.clean" ] && cmp -s "$dir/$p.1.clean" "$dir/$p.2.clean" && cmp -s "$dir/$p.1.clean" "$dir/$p.3.clean"; then cp "$dir/$p.1.clean" "test/expected/$p"; echo "$p: $(wc -l < "test/expected/$p") lines"
  else echo "$p doesn't always print the same on Linux"; diff "$dir/$p.1.clean" "$dir/$p.2.clean" || diff "$dir/$p.1.clean" "$dir/$p.3.clean" || true; bad=1; fi
done
exit $bad
