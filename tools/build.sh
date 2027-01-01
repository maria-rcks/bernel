#!/bin/sh
# Builds out/bernel, an ELF file that `qemu -kernel` boots. Run it anywhere with Blood, clang, LLVM and lld.
#
# Blood has no freestanding x86-64 target. It can write its units as LLVM bitcode, so this takes those,
# leaves out Blood's own runtime (it wants libc, threads and signals), adds arch/, and compiles the whole
# as one program with kernel rules: no red zone, no vector registers, high-half code model.
set -eu
cd "$(dirname "$0")/.."
# Without lld, Blood writes machine code instead of bitcode and doesn't say so.
for t in blood clang ld.lld llvm-nm llvm-link llvm-objcopy opt llc; do
  command -v $t > /dev/null || { echo "error: $t is not installed"; exit 1; }
done
tools/places.sh
rm -rf out/bc out/bernel; mkdir -p out/bc
CPU=${BERNEL_CPU:-x86-64-v2}

tools/gen-hw.sh blood | cmp -s - kernel/hw.blood || tools/gen-hw.sh blood > kernel/hw.blood
# Blood has lld join its bitcode to machine code before it goes into the library. So this puts a script in the place of
# lld that first keeps a copy of all it is given. It is outside of this folder, where Blood wants no links.
llvm=$(dirname "$(readlink -f "$(command -v ld.lld)")"); w=$(mktemp -d); trap 'rm -rf "$w"' EXIT
ln -s "$llvm"/* "$w/"; rm "$w/ld.lld"
cat > "$w/ld.lld" <<END
#!/bin/sh
for a; do case \$a in @*) grep '\.o"*\$' "\${a#@}" | tr -d '"' | xargs -I{} cp {} "$PWD/out/bc/" || exit 1 ;; esac; done
exec "$llvm/ld.lld" "\$@"
END
chmod +x "$w/ld.lld"
BLOOD_LLVM_BIN=$w BLOOD_CPU=generic blood build bernel --emit staticlib --lto full -o out/blood.a
[ -n "$(ls out/bc)" ] || { echo 'error: Blood gave lld no bitcode'; exit 1; }
units= objects=
for f in out/bc/*; do
  # Since 0.0.29 the names of functions, for the message when a check fails, come as an object file. That is for the end.
  if [ "$(head -c 2 "$f")" != BC ]; then objects="$objects $f"; continue; fi
  if llvm-nm "$f" 2>/dev/null | grep -q ' __blood_rt_init$'; then continue; fi
  units="$units $f"
done
tools/gen-hw.sh ir > out/hw.ll
llvm-link $units out/hw.ll -S -o out/linked.ll 2> out/link.log || { cat out/link.log; exit 1; }
sed -i -e '/^attributes #/{s/ "frame-pointer"="[a-z-]*"//;s/ { / { noredzone "frame-pointer"="all" /}' \
  -e 's/^target triple = .*/target triple = "x86_64-unknown-none-elf"/' out/linked.ll
opt -passes='internalize,default<O2>' -mcpu="$CPU" \
  -internalize-public-api-list=bn_main,bn_run,bn_ap_main,bn_ap_run,bn_trap,bn_syscall,bn_thread,bn_blood_trap out/linked.ll -S -o out/kernel.ll
llc -O2 -mcpu="$CPU" -mattr=-mmx,-sse,-sse2,-sse3,-ssse3,-sse4.1,-sse4.2,-avx,-avx2,-x87,+soft-float \
  -code-model=kernel -relocation-model=static -function-sections out/kernel.ll -o out/kernel.s
if grep -nE '%fs:|@TPOFF' out/kernel.s | head -5 | grep .; then echo 'error: the code uses thread-local storage'; exit 1; fi
clang -target x86_64-unknown-none-elf -c out/kernel.s -o out/kernel.o
# The page for programs: a shared library of its own, of which the kernel only holds the bytes.
clang -target x86_64-unknown-linux-gnu -c arch/vdso.S -o out/vdso.o
ld.lld -s -shared -soname linux-vdso.so.1 --hash-style=both --eh-frame-hdr -z rodynamic -T arch/vdso.ld -o out/vdso.so out/vdso.o
llvm-objcopy --strip-sections out/vdso.so out/vdso.bin
[ "$(wc -c < out/vdso.bin)" = 4096 ] || { echo "error: the page for programs has $(wc -c < out/vdso.bin) bytes"; exit 1; }
clang -target x86_64-unknown-none-elf -c arch/boot.S -o out/boot.o

link() { ld.lld -T arch/kernel.ld -z max-page-size=4096 --gc-sections -o "$1" out/boot.o out/kernel.o $objects $2; }
link out/pass1 ''
tools/ksyms.sh out/pass1 > out/ksyms.S
clang -target x86_64-unknown-none-elf -c out/ksyms.S -o out/ksyms.o
link out/bernel out/ksyms.o
llvm-size out/bernel
