#!/bin/sh
# Packs the small archive the boot times are measured with, the same for every kernel: out/boot.cpio.
set -eu
cd "$(dirname "$0")/.."
mkdir -p out
to=$(mktemp -d); trap 'rm -rf "$to"' EXIT
# Unikraft only loads programs that can lie anywhere.
musl-gcc -static-pie -fPIE -O2 -s -o "$to"/first bench/first.c
musl-gcc -static -O2 -s -o "$to"/free bench/free.c
mkdir "$to"/bin; cp "$(command -v busybox)" "$to"/bin/busybox
for n in sh sed tr seq sort awk md5sum ls wc sleep; do ln -s busybox "$to"/bin/$n; done
cp bench/boot.sh "$to"/boot.sh; chmod +x "$to"/boot.sh
(cd "$to" && find . -mindepth 1 | sed 's/^..//' | cpio --quiet -o -H newc) > "$to.cpio"
mv "$to.cpio" out/boot.cpio
# For gVisor, which takes files instead of an archive.
mkdir -p out/boot; cp "$to"/first out/boot/first
