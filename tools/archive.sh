#!/bin/sh
# Builds test/programs with musl, statically, and packs them as out/programs.cpio.
set -eu
cd "$(dirname "$0")/.."
mkdir -p out
# Outside the tree: Blood lists every folder of the package, and fails if one goes away meanwhile.
to=$(mktemp -d); trap 'rm -rf "$to"' EXIT
# These run in the background, where a failure would go unnoticed.
cc() { musl-gcc -static -O2 -w "$@" || touch "$to.failed"; }
for p in hello groups memory frames files paths copies names mounts locks notify unix inet wire terminal events honest truth users limits clone pidfd sched timers select holes diag formats pressure lost busy disk exchange fsbench process threads maps fuzz bench gs; do cc -o "$to"/$p test/programs/$p.c & done
cc -o "$to"/proc-test test/programs/proc.c &
# These need the interface headers of the kernel, which musl leaves to the system.
cc -idirafter /usr/include -idirafter /usr/include/x86_64-linux-gnu -o "$to"/netlink test/programs/netlink.c &
cc -idirafter /usr/include -idirafter /usr/include/x86_64-linux-gnu -o "$to"/harm test/programs/harm.c &
cc -idirafter /usr/include -idirafter /usr/include/x86_64-linux-gnu -o "$to"/edges test/programs/edges.c &
cc -DSTEP -o "$to"/step test/programs/gs.c &
cc -static-pie -fPIE -o "$to"/pie test/programs/hello.c &
clang -static -O2 -o "$to"/glibc test/programs/hello.c &
clang -static -O2 -w -o "$to"/threads-glibc test/programs/threads.c &
for r in 1 2 3 4 5 6 7 8; do cc -DRULE=$r -o "$to"/rule$r test/programs/rights.c & done
if [ -r out/blibc/lib/libc.a ]; then
  clang -O2 -c -o out/blibc/hello.o test/programs/blibc.c
  clang -static -nostdlib -fuse-ld=lld -Wl,--gc-sections out/blibc/lib/crt1.o out/blibc/hello.o out/blibc/lib/libc.a -o "$to"/blibc
fi
wait
if [ -e "$to.failed" ]; then rm -f "$to.failed" out/programs.cpio; echo "a test program did not build" >&2; exit 1; fi
# Dynamic ones, with the loader and libraries of the machine that builds them. glibc loads libgcc_s by itself when a
# thread ends early.
clang -O2 -o "$to"/dynamic test/programs/hello.c
clang -O2 -w -o "$to"/dynamic-threads test/programs/threads.c
for f in $(ldd "$to"/dynamic-threads | grep -oE '/[^ ]+') $(ldconfig -p | grep -oE '/.*x86.64.*/libgcc_s\.so\.1$' | head -1); do mkdir -p "$to$(dirname "$f")"; cp -L "$f" "$to$f"; done
# A static busybox, if there is one, under the names the test script uses.
if busybox=$(command -v busybox) && file -L "$busybox" | grep -q 'static'; then
  mkdir -p "$to"/bin
  cp "$busybox" "$to"/bin/busybox
  for n in sh tr sort head sed awk seq md5sum sleep cat stty wc yes uniq dd test echo true false kill date hostname; do ln -s busybox "$to"/bin/$n; done
  cp test/script.sh "$to"/script.sh
  cp test/first.sh "$to"/first.sh
  chmod +x "$to"/script.sh "$to"/first.sh
fi
# What Ubuntu's Linux needs for test/programs/diag.c and formats.c and has in modules: inet_diag,
# tcp_diag, udp_diag, raw_diag, unix_diag, binfmt_misc.
if [ -d out/modules ]; then cp -r out/modules "$to"/modules; fi
(cd "$to" && find . -mindepth 1 | sed 's/^..//' | cpio --quiet -o -H newc) > "$to.cpio"
mv "$to.cpio" out/programs.cpio
ls "$to" | tr '\n' ' '; echo
