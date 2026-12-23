#!/bin/sh
# Builds test/programs with musl, statically, and packs them as out/programs.cpio.
set -eu
cd "$(dirname "$0")/.."
rm -rf out/programs; mkdir -p out/programs
cc() { musl-gcc -static -O2 -w "$@"; }
for p in hello memory files fuzz bench gs; do cc -o out/programs/$p test/programs/$p.c & done
cc -DSTEP -o out/programs/step test/programs/gs.c &
cc -static-pie -fPIE -o out/programs/pie test/programs/hello.c &
clang -static -O2 -o out/programs/glibc test/programs/hello.c &
for r in 1 2 3 4 5 6 7 8; do cc -DRULE=$r -o out/programs/rule$r test/programs/rights.c & done
if [ -r out/blibc/lib/libc.a ]; then
  clang -O2 -c -o out/blibc/hello.o test/programs/blibc.c
  clang -static -nostdlib -fuse-ld=lld -Wl,--gc-sections out/blibc/lib/crt1.o out/blibc/hello.o out/blibc/lib/libc.a -o out/programs/blibc
fi
wait
(cd out/programs && ls | cpio --quiet -o -H newc) > out/programs.cpio
ls out/programs | tr '\n' ' '; echo
