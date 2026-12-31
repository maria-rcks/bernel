#!/bin/sh
# Writes the two halves of the hardware layer from one table, so they can't drift:
#   gen-hw.sh ir     LLVM IR with one small always-inlined function per operation
#   gen-hw.sh blood  the `extern service` that declares them to Blood
# Blood has no inline assembly, and its raw memory access needs `std.Unsafe`, which a plain entry
# point can't provide. Whole-program linking inlines these, so an operation costs its instruction.
set -eu
mode=$1

# name | Blood parameters | Blood result | IR parameters | IR result | IR body (';;' separates lines)
table() {
for b in 8 16 32 64; do
echo "r$b|at: u64|u$b|i64 %a|i$b|%p = inttoptr i64 %a to ptr;;%v = load i$b, ptr %p, align 1;;ret i$b %v"
echo "w$b|at: u64, v: u$b||i64 %a, i$b %v|void|%p = inttoptr i64 %a to ptr;;store i$b %v, ptr %p, align 1;;ret void"
done
for b in 8 16 32 64; do
[ $b = 64 ] && align=4 || align=$((b/8))
echo "vr$b|at: u64|u$b|i64 %a|i$b|%p = inttoptr i64 %a to ptr;;%v = load volatile i$b, ptr %p, align $align;;ret i$b %v"
echo "vw$b|at: u64, v: u$b||i64 %a, i$b %v|void|%p = inttoptr i64 %a to ptr;;store volatile i$b %v, ptr %p, align $align;;ret void"
done
for b in 32 64; do
echo "load_acq$b|at: u64|u$b|i64 %a|i$b|%p = inttoptr i64 %a to ptr;;%v = load atomic i$b, ptr %p acquire, align $((b/8));;ret i$b %v"
echo "store_rel$b|at: u64, v: u$b||i64 %a, i$b %v|void|%p = inttoptr i64 %a to ptr;;store atomic i$b %v, ptr %p release, align $((b/8));;ret void"
echo "swap$b|at: u64, v: u$b|u$b|i64 %a, i$b %v|i$b|%p = inttoptr i64 %a to ptr;;%o = atomicrmw xchg ptr %p, i$b %v seq_cst;;ret i$b %o"
echo "add$b|at: u64, v: u$b|u$b|i64 %a, i$b %v|i$b|%p = inttoptr i64 %a to ptr;;%o = atomicrmw add ptr %p, i$b %v seq_cst;;ret i$b %o"
echo "cas$b|at: u64, old: u$b, new: u$b|u$b|i64 %a, i$b %e, i$b %n|i$b|%p = inttoptr i64 %a to ptr;;%r = cmpxchg ptr %p, i$b %e, i$b %n seq_cst seq_cst;;%o = extractvalue { i$b, i1 } %r, 0;;ret i$b %o"
done
echo 'zero|at: u64, len: u64||i64 %a, i64 %n|void|%p = inttoptr i64 %a to ptr;;call void @llvm.memset.p0.i64(ptr %p, i8 0, i64 %n, i1 false);;ret void'
echo 'copy|to: u64, from: u64, len: u64||i64 %t, i64 %f, i64 %n|void|%p = inttoptr i64 %t to ptr;;%q = inttoptr i64 %f to ptr;;call void @llvm.memmove.p0.p0.i64(ptr %p, ptr %q, i64 %n, i1 false);;ret void'
echo 'out8|port: u16, v: u8||i16 %p, i8 %v|void|call void asm sideeffect "outb $1, $0", "{dx},{ax}"(i16 %p, i8 %v);;ret void'
echo 'out32|port: u16, v: u32||i16 %p, i32 %v|void|call void asm sideeffect "outl $1, $0", "{dx},{ax}"(i16 %p, i32 %v);;ret void'
echo 'out16|port: u16, v: u16||i16 %p, i16 %v|void|call void asm sideeffect "outw $1, $0", "{dx},{ax}"(i16 %p, i16 %v);;ret void'
echo 'in16|port: u16|u16|i16 %p|i16|%v = call i16 asm sideeffect "inw $1, $0", "={ax},{dx}"(i16 %p);;ret i16 %v'
echo 'in8|port: u16|u8|i16 %p|i8|%v = call i8 asm sideeffect "inb $1, $0", "={ax},{dx}"(i16 %p);;ret i8 %v'
echo 'in32|port: u16|u32|i16 %p|i32|%v = call i32 asm sideeffect "inl $1, $0", "={ax},{dx}"(i16 %p);;ret i32 %v'
# Written in arch/boot.S: no body here.
echo 'user_copy|to: u64, from: u64, len: u64|u64|i64, i64, i64|i64|'
echo 'user_zero|to: u64, len: u64|u64|i64, i64|i64|'
echo 'user_cas|at: u64, old: u32, new: u32|u64|i64, i32, i32|i64|'
echo 'user_enter|frame: u64||i64|void|'
echo 'thread_switch|save: u64, next: u64, off: u64||i64, i64, i64|void|'
echo 'stack_switch|top: u64, entry: u64, arg: u64||i64, i64, i64|void|'
# LLVM makes `mfence` of its own, which takes about four times as long as any locked instruction, and orders no more.
echo 'fence||||void|call void asm sideeffect "lock orl $$0, -4(%rsp)", "~{memory},~{flags}"();;ret void'
echo 'or64|at: u64, v: u64|u64|i64 %a, i64 %v|i64|%p = inttoptr i64 %a to ptr;;%o = atomicrmw or ptr %p, i64 %v seq_cst;;ret i64 %o'
echo 'and64|at: u64, v: u64|u64|i64 %a, i64 %v|i64|%p = inttoptr i64 %a to ptr;;%o = atomicrmw and ptr %p, i64 %v seq_cst;;ret i64 %o'
echo 'crc32c|crc: u64, v: u64|u64|i64 %c, i64 %v|i64|%r = call i64 asm "crc32q $1, $0", "=r,r,0,~{flags}"(i64 %v, i64 %c);;ret i64 %r'
echo 'crc32c8|crc: u64, v: u8|u64|i64 %c, i8 %v|i64|%r = call i64 asm "crc32b $1, $0", "=r,q,0,~{flags}"(i8 %v, i64 %c);;ret i64 %r'
# A call to KVM: AMD's instruction and Intel's.
echo 'vmmcall|what: u64, a: u64, b: u64||i64 %n, i64 %a, i64 %b|void|%r = call i64 asm sideeffect "vmmcall", "={ax},0,{bx},{cx},~{memory}"(i64 %n, i64 %a, i64 %b);;ret void'
echo 'vmmcall4|what: u64, a: u64, b: u64, c: u64, d: u64|u64|i64 %n, i64 %a, i64 %b, i64 %c, i64 %d|i64|%r = call i64 asm sideeffect "vmmcall", "={ax},0,{bx},{cx},{dx},{si},~{memory}"(i64 %n, i64 %a, i64 %b, i64 %c, i64 %d);;ret i64 %r'
echo 'vmcall4|what: u64, a: u64, b: u64, c: u64, d: u64|u64|i64 %n, i64 %a, i64 %b, i64 %c, i64 %d|i64|%r = call i64 asm sideeffect "vmcall", "={ax},0,{bx},{cx},{dx},{si},~{memory}"(i64 %n, i64 %a, i64 %b, i64 %c, i64 %d);;ret i64 %r'
echo 'vmcall|what: u64, a: u64, b: u64||i64 %n, i64 %a, i64 %b|void|%r = call i64 asm sideeffect "vmcall", "={ax},0,{bx},{cx},~{memory}"(i64 %n, i64 %a, i64 %b);;ret void'
echo 'rdrand||u64||i64|%v = call i64 asm sideeffect "1: rdrand $0; jnc 1b", "=r,~{flags}"();;ret i64 %v'
echo 'xsetbv|v: u64||i64 %v|void|%l = trunc i64 %v to i32;;%s = lshr i64 %v, 32;;%h = trunc i64 %s to i32;;call void asm sideeffect "xsetbv", "{cx},{ax},{dx}"(i32 0, i32 %l, i32 %h);;ret void'
echo 'xsave|at: u64||i64 %a|void|call void asm sideeffect "xsave64 ($0)", "r,{ax},{dx},~{memory}"(i64 %a, i32 -1, i32 -1);;ret void'
echo 'rdfsbase||u64||i64|%v = call i64 asm sideeffect "rdfsbase $0", "=r"();;ret i64 %v'
echo 'wrfsbase|v: u64||i64 %v|void|call void asm sideeffect "wrfsbase $0", "r"(i64 %v);;ret void'
# The user's %gs base while the kernel runs. Interrupts must be off.
echo 'user_gs||u64||i64|%v = call i64 asm sideeffect "swapgs; rdgsbase $0; swapgs", "=r"();;ret i64 %v'
echo 'set_user_gs|v: u64||i64 %v|void|call void asm sideeffect "swapgs; wrgsbase $0; swapgs", "r"(i64 %v);;ret void'
echo 'xrstor|at: u64||i64 %a|void|call void asm sideeffect "xrstor64 ($0)", "r,{ax},{dx},~{memory}"(i64 %a, i32 -1, i32 -1);;ret void'
echo 'run_at|at: u64||i64 %a|void|call void asm sideeffect "callq *$0", "r,~{memory},~{flags},~{rax},~{rcx},~{rdx},~{rsi},~{rdi},~{r8},~{r9},~{r10},~{r11}"(i64 %a);;ret void'
for op in pause cli sti hlt lfence wbinvd; do echo "$op||||void|call void asm sideeffect \"$op\", \"~{memory}\"();;ret void"; done
echo 'sti_hlt||||void|call void asm sideeffect "sti; hlt", "~{memory}"();;ret void'
echo 'irq_save||u64||i64|%f = call i64 asm sideeffect "pushfq; popq $0; cli", "=r,~{memory}"();;ret i64 %f'
echo 'irq_restore|flags: u64||i64 %f|void|call void asm sideeffect "pushq $0; popfq", "r,~{memory},~{flags}"(i64 %f);;ret void'
echo 'rdtsc||u64||i64|%r = call { i64, i64 } asm sideeffect "rdtsc", "={ax},={dx}"();;%l = extractvalue { i64, i64 } %r, 0;;%h = extractvalue { i64, i64 } %r, 1;;%s = shl i64 %h, 32;;%v = or i64 %s, %l;;ret i64 %v'
echo 'rdmsr|id: u32|u64|i32 %i|i64|%r = call { i64, i64 } asm sideeffect "rdmsr", "={ax},={dx},{cx}"(i32 %i);;%l = extractvalue { i64, i64 } %r, 0;;%h = extractvalue { i64, i64 } %r, 1;;%s = shl i64 %h, 32;;%v = or i64 %s, %l;;ret i64 %v'
echo 'wrmsr|id: u32, v: u64||i32 %i, i64 %v|void|%l = trunc i64 %v to i32;;%s = lshr i64 %v, 32;;%h = trunc i64 %s to i32;;call void asm sideeffect "wrmsr", "{cx},{ax},{dx},~{memory}"(i32 %i, i32 %l, i32 %h);;ret void'
# cpuid packs two registers in one result: low half first.
echo 'cpuid_ab|leaf: u32, sub: u32|u64|i32 %a, i32 %c|i64|%r = call { i32, i32, i32, i32 } asm sideeffect "cpuid", "={ax},={bx},={cx},={dx},0,2"(i32 %a, i32 %c);;%x = extractvalue { i32, i32, i32, i32 } %r, 0;;%y = extractvalue { i32, i32, i32, i32 } %r, 1;;%l = zext i32 %x to i64;;%h = zext i32 %y to i64;;%s = shl i64 %h, 32;;%v = or i64 %s, %l;;ret i64 %v'
echo 'cpuid_cd|leaf: u32, sub: u32|u64|i32 %a, i32 %c|i64|%r = call { i32, i32, i32, i32 } asm sideeffect "cpuid", "={ax},={bx},={cx},={dx},0,2"(i32 %a, i32 %c);;%x = extractvalue { i32, i32, i32, i32 } %r, 2;;%y = extractvalue { i32, i32, i32, i32 } %r, 3;;%l = zext i32 %x to i64;;%h = zext i32 %y to i64;;%s = shl i64 %h, 32;;%v = or i64 %s, %l;;ret i64 %v'
for n in 0 2 3 4; do
echo "cr$n||u64||i64|%v = call i64 asm sideeffect \"movq %cr$n, \$0\", \"=r,~{memory}\"();;ret i64 %v"
echo "set_cr$n|v: u64||i64 %v|void|call void asm sideeffect \"movq \$0, %cr$n\", \"r,~{memory}\"(i64 %v);;ret void"
done
echo 'invlpg|at: u64||i64 %a|void|call void asm sideeffect "invlpg ($0)", "r,~{memory}"(i64 %a);;ret void'
echo 'lgdt|at: u64||i64 %a|void|call void asm sideeffect "lgdt ($0)", "r,~{memory}"(i64 %a);;ret void'
echo 'lidt|at: u64||i64 %a|void|call void asm sideeffect "lidt ($0)", "r,~{memory}"(i64 %a);;ret void'
echo 'ltr|sel: u16||i16 %s|void|call void asm sideeffect "ltr $0", "r,~{memory}"(i16 %s);;ret void'
# Reload every segment register from the current GDT: code 0x08, data 0x10, %gs and %fs empty.
echo 'load_segments||||void|call void asm sideeffect "pushq $$8; leaq 1f(%rip), %rax; pushq %rax; lretq; 1: movw $$16, %ax; movw %ax, %ds; movw %ax, %es; movw %ax, %ss; xorl %eax, %eax; movw %ax, %fs; movw %ax, %gs", "~{rax},~{memory}"();;ret void'
# This processor's block, through %gs. Loads and stores, so LLVM keeps them after the write that sets %gs.
echo 'cpu||u64||i64|%v = load i64, ptr addrspace(256) null, align 8;;ret i64 %v'
echo 'cpu_r64|at: u64|u64|i64 %a|i64|%p = inttoptr i64 %a to ptr addrspace(256);;%v = load i64, ptr addrspace(256) %p, align 8;;ret i64 %v'
echo 'cpu_w64|at: u64, v: u64||i64 %a, i64 %v|void|%p = inttoptr i64 %a to ptr addrspace(256);;store i64 %v, ptr addrspace(256) %p, align 8;;ret void'
echo 'rbp||u64||i64|%v = call i64 asm sideeffect "movq %rbp, $0", "=r"();;ret i64 %v'
echo 'breakpoint||||void|call void asm sideeffect "int3", "~{memory}"();;ret void'
# A call to UEFI, which has its own way to pass arguments. A function that wants fewer ignores the rest.
echo 'efi|at: u64, a: u64, b: u64, c: u64, d: u64, e: u64|u64|i64 %f, i64 %a, i64 %b, i64 %c, i64 %d, i64 %e|i64|%p = inttoptr i64 %f to ptr;;%v = call win64cc i64 %p(i64 %a, i64 %b, i64 %c, i64 %d, i64 %e);;ret i64 %v'
# From the boot program into the kernel: its page tables, its entry, and the two addresses that wants.
echo 'kernel_enter|tables: u64, entry: u64, info: u64, metal: u64||i64 %t, i64 %e, i64 %i, i64 %m|void|call void asm sideeffect "movq $0, %cr3; jmpq *$1", "r,r,{di},{si},~{memory}"(i64 %t, i64 %e, i64 %i, i64 %m);;ret void'
# Addresses the linker script and arch/boot.S define.
for s in $SYMBOLS; do echo "at_$s||u64||i64|ret i64 ptrtoint (ptr @$s to i64)"; done
}
SYMBOLS='k_text k_text_end k_rodata k_rodata_end k_data k_end k_vars k_boot_stack_top k_boot_pml4 k_vectors k_syms k_tramp k_tramp_end k_tramp_args k_ap_entry k_syscall k_user_copy k_user_copy_end k_user_copy_fix k_smap_sites k_smap_sites_end k_thread_start k_entry k_entry_end k_vdso k_metal loader_page bn_ap_run'

# LLVM ignores a clobber it doesn't know, and then keeps a comparison across an instruction that destroys it.
# The flags are called ~{flags} here, not ~{cc} as in C.
if table | grep -oE '~\{[a-z0-9]+\}' | sort -u | grep -vE '\{(memory|flags|rax|rcx|rdx|rsi|rdi|r8|r9|r10|r11)\}' >&2; then
  echo 'error: unknown clobber above' >&2
  exit 1
fi

case $mode in
ir)
  echo 'target triple = "x86_64-unknown-none-elf"'
  echo 'declare void @llvm.memset.p0.i64(ptr, i8, i64, i1)'
  echo 'declare void @llvm.memmove.p0.p0.i64(ptr, ptr, i64, i1)'
  for s in $SYMBOLS; do [ $s = bn_ap_run ] || echo "@$s = external hidden global i8"; done
  echo 'declare void @bn_ap_run(i64)'
  table | awk -F'|' '{ body=$0; for(i=1;i<=5;i++) sub(/^[^|]*\|/,"",body); gsub(/;;/,"\n  ",body)
    if (body == "") printf "declare %s @bn_%s(%s) nounwind\n", $5, $1, $4
    else printf "define %s @bn_%s(%s) alwaysinline nounwind {\n  %s\n}\n", $5, $1, $4, body }'
  ;;
blood)
  echo '// Generated by tools/gen-hw.sh from its table. Change that file, not this one.'
  echo 'namespace bernel'
  echo
  echo '/// Raw memory, atomics and privileged instructions. Every function that touches the machine needs it.'
  echo 'pub extern service Hw {'
  table | awk -F'|' '{ r = $3 == "" ? "" : " -> " $3; printf "    fn %s(%s)%s = \"bn_%s\";\n", $1, $2, r, $1 }'
  echo '}'
  ;;
esac
