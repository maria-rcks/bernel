// What can't be Blood: the way into long mode, interrupt entry, the start of the other processors,
// and the memory functions LLVM calls on its own.
//
// A loader that speaks PVH (QEMU -kernel, Firecracker, Cloud Hypervisor) enters at pvh_start in
// 32-bit protected mode, paging off, with %ebx holding the physical address of the start info.

#define KBASE 0xffffffff80000000
#define PHYS(x) ((x) - KBASE)

    .section .note.pvh, "a", @note
    .align 4
    .long 4, 4, 18                  // name size, value size, XEN_ELFNOTE_PHYS32_ENTRY
    .asciz "Xen"
    .long PHYS(pvh_start)
    .align 4
    .long 7, 8, 1                   // for our own boot program: where it enters, see metal_start
    .asciz "bernel"
    .align 4
    .quad metal_start

// ---- first processor: 32-bit entry to 64-bit high half

    .section .text.boot, "ax"
    .code32
    .globl pvh_start
pvh_start:
    cli
    cld
    movl %ebx, %ebp
    // Everything that begins as zero, the stack and the tables below included. Some loaders leave there what was in memory
    // before: a pattern, or the counters of the kernel that ran last.
    movl $PHYS(k_bss), %edi
    movl $PHYS(k_end), %ecx
    subl %edi, %ecx
    xorl %eax, %eax
    rep stosb
    movl $PHYS(k_boot_stack_top), %esp

    // One table of 2 MiB pages covers the first GiB, seen from three places: identity, the direct
    // map, and the kernel image. Blood replaces all of it.
    movl $PHYS(k_boot_pd), %edi
    movl $0x83, %eax
    xorl %ecx, %ecx
1:  movl %eax, (%edi,%ecx,8)
    movl $0, 4(%edi,%ecx,8)
    addl $0x200000, %eax
    incl %ecx
    cmpl $512, %ecx
    jne 1b
    movl $PHYS(k_boot_pd) + 3, PHYS(k_boot_pdpt)
    movl $PHYS(k_boot_pd) + 3, PHYS(k_boot_pdpt) + 510 * 8
    movl $PHYS(k_boot_pdpt) + 3, PHYS(k_boot_pml4)
    movl $PHYS(k_boot_pdpt) + 3, PHYS(k_boot_pml4) + 256 * 8
    movl $PHYS(k_boot_pdpt) + 3, PHYS(k_boot_pml4) + 511 * 8

    movl %cr4, %eax
    orl $0x20, %eax                 // PAE
    movl %eax, %cr4
    movl $PHYS(k_boot_pml4), %eax
    movl %eax, %cr3
    movl $0xc0000080, %ecx          // EFER
    rdmsr
    orl $0x900, %eax                // LME, NXE
    wrmsr
    movl $0x80010011, %eax          // PG, WP, ET, PE
    movl %eax, %cr0
    lgdt PHYS(boot_gdt_ptr)
    ljmp $8, $PHYS(1f)
    .code64
1:  movw $16, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    xorl %eax, %eax
    movw %ax, %fs
    movw %ax, %gs
    movabsq $2f, %rax
    jmpq *%rax
2:  movl %ebp, %edi
    xorl %esi, %esi
boot_common:
    movq $k_boot_stack_top, %rsp
    xorl %ebp, %ebp                 // ends the frame chain
    pushq $0
    call bn_main
    movq %rax, %rsp                 // a stack with a gap under it
    xorl %ebp, %ebp
    pushq $0
    call bn_run
    ud2

// The boot program for PCs (metal/loader.blood) enters here in 64-bit mode, on tables that map all memory at its own
// address and in the direct map, and the image where it is linked. %rdi and %rsi are for bn_main.
metal_start:
    cli
    cld
    movl $0xc0000080, %ecx          // EFER
    rdmsr
    orl $0x800, %eax                // NXE
    wrmsr
    movl $0x80010033, %eax          // PG, WP, NE, ET, MP, PE
    movq %rax, %cr0
    lgdt boot_gdt_ptr64(%rip)
    movw $16, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    xorl %eax, %eax
    movw %ax, %fs
    movw %ax, %gs
    movq $k_boot_stack_top, %rsp
    pushq $8
    pushq $boot_common
    lretq

// ---- other processors: 16-bit entry at a page below 1 MiB, where Blood copies k_tramp

    .section .rodata.tramp, "a"
    .balign 16
    .globl k_tramp, k_tramp_end, k_tramp_args
    .code16
k_tramp:
    cli
    cld
    movw %cs, %ax
    movw %ax, %ds
    movw %ax, %ss
    xorl %ebx, %ebx
    movw %ax, %bx
    shll $4, %ebx                   // %ebx = the physical address of k_tramp
    lgdtl tramp_gdt_ptr - k_tramp
    movl %cr0, %eax
    orb $1, %al
    movl %eax, %cr0
    ljmpl *(tramp_far32 - k_tramp)
    .code32
tramp32:
    movw $16, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movl %cr4, %eax
    orl $0x20, %eax
    movl %eax, %cr4
    movl (k_tramp_args - k_tramp)(%ebx), %eax
    movl %eax, %cr3
    movl $0xc0000080, %ecx
    rdmsr
    orl $0x900, %eax
    wrmsr
    movl $0x80010011, %eax
    movl %eax, %cr0
    ljmpl *(tramp_far64 - k_tramp)(%ebx)
    .code64
tramp64:
    // All come through here at once. A ticket says which processor's block, and with it which stack, is whose.
    movl $1, %eax
    lock xaddl %eax, (k_tramp_args - k_tramp + 8)(%rbx)
    movq (k_tramp_args - k_tramp + 16)(%rbx), %rdx
    movq (%rdx,%rax,8), %rdi
    testq %rdi, %rdi
    jz 3f
    movq 48(%rdi), %rsp             // C_STACK
    movq (k_tramp_args - k_tramp + 24)(%rbx), %rax
    xorl %ebp, %ebp
    pushq $0
    jmpq *%rax
3:  cli                             // more processors than the tables named
    hlt
    jmp 3b
    .balign 8
tramp_gdt:
    .quad 0, 0x00af9a000000ffff, 0x00cf92000000ffff, 0x00cf9a000000ffff
    // Blood adds the physical address of the copy to the three words that need it.
tramp_gdt_ptr:
    .word 31
    .long tramp_gdt - k_tramp
    .word 0
tramp_far32:
    .long tramp32 - k_tramp
    .long 24
tramp_far64:
    .long tramp64 - k_tramp
    .long 8
    .balign 8
k_tramp_args:                       // page table, next ticket, table of blocks, entry
    .quad 0, 0, 0, 0
    .globl k_tramp_fix
k_tramp_fix:                        // offsets of the words to relocate
    .long tramp_gdt_ptr - k_tramp + 2, tramp_far32 - k_tramp, tramp_far64 - k_tramp, 0
k_tramp_end:

    .text
    .code64
    .globl k_ap_entry
k_ap_entry:
    call bn_ap_main
    ud2

// ---- the page for programs, see arch/vdso.S

    .section .rodata.vdso, "a"
    .balign 16
    .globl k_vdso
k_vdso:
    .incbin "out/vdso.bin"

// ---- interrupt and exception entry
//
// These pages are all of the kernel's code that a program's page tables show, where programs have their own (see
// metal/isolate.blood). So everything up to the switch to the kernel's tables, and from the switch back, must be in here
// and touch nothing but the processor's block and its trap stacks.

    .text
    .balign 4096
    .globl k_entry, k_entry_end
k_entry:
    .globl k_vectors
k_vectors:                          // 256 entries, 16 bytes each
    .set v, 0
    .rept 256
    .balign 16
    .if (v == 8) || (v >= 10 && v <= 14) || (v == 17) || (v == 21) || (v == 29) || (v == 30)
    .else
    pushq $0
    .endif
    pushq $v
    .if (v == 1) || (v == 2) || (v == 8) || (v == 18)
    jmp trap_entry_own_stack
    .else
    jmp trap_entry
    .endif
    .set v, v + 1
    .endr

// Bytes a processor without SMAP must not run. Boot writes the instruction over each no-op. An entry of the table is an
// address, up to seven bytes for it, and what they are for: 0 SMAP, 1 to 3 as below. See metal/defend.blood.
    .macro smap_site bytes:vararg
8:  .byte 0x0f, 0x1f, 0x00
    .pushsection .rodata.smap, "a"
    .quad 8b
    .byte \bytes, 0, 0, 0, 0, 0
    .popsection
    .endm
    .macro user_open
    smap_site 0x0f, 0x01, 0xcb      // stac
    .endm
    .macro user_close
    smap_site 0x0f, 0x01, 0xca      // clac
    .endm

// Where defenses against processor bugs go; DESIGN.md says which.
// entry_fence: after the branch that decides about swapgs, before the first use of %gs.
    .macro entry_fence
8:  .byte 0x0f, 0x1f, 0x00
    .pushsection .rodata.smap, "a"
    .quad 8b
    .byte 0x0f, 0xae, 0xe8, 0, 0, 0, 0, 2           // lfence
    .popsection
    .endm
// apart: where the tables must be switched, go to `there` instead.
    .macro apart there
8:  .byte 0x0f, 0x1f, 0x80, 0, 0, 0, 0
    .pushsection .rodata.smap, "a"
    .quad 8b
    .byte 0xe9                                      // jmp there
    .long \there - 8b - 5
    .byte 0x66, 0x90, 3
    .popsection
    .endm
// after_entry: on the kernel's stack, all registers saved, before the first return or branch that could be misled.
    .macro after_entry
    .endm
// before_exit: registers still hold the kernel's values, interrupts are off, nothing secret is loaded after it.
    .macro before_exit
8:  .byte 0x0f, 0x1f, 0x80, 0, 0, 0, 0
    .pushsection .rodata.smap, "a"
    .quad 8b
    .byte 0x0f, 0x00, 0x2d                          // verw k_data_selector(%rip), which clears the buffers
    .long k_data_selector - 8b - 7
    .byte 1
    .popsection
    .endm

    .macro push_registers
    pushq %rdi
    pushq %rsi
    pushq %rdx
    pushq %rcx
    pushq %rax
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    .endm
    .macro pop_registers
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rax
    popq %rcx
    popq %rdx
    popq %rsi
    popq %rdi
    .endm

k_data_selector:
    .word 16
    .balign 16
trap_entry:
    testb $3, 24(%rsp)
    jz trap_on_stack
    swapgs
    apart trap_apart
trap_on_stack:
    entry_fence
    push_registers
    after_entry
    cld
    user_close
    movq %rsp, %rdi
    movq %rsp, %rbx
    xorl %ebp, %ebp
    andq $-16, %rsp
    call bn_trap
    movq %rbx, %rsp
trap_leave:
    before_exit
    pop_registers
    testb $3, 24(%rsp)
    jz 1f
    apart leave_apart
    swapgs
1:  addq $16, %rsp
    iretq

// Double fault, NMI, debug and machine check can hit anywhere, also where %gs is still the user's. Their
// stacks are a page each and hold the processor's block in the last word, so they never ask %gs.
    .balign 16
trap_entry_own_stack:
    testb $3, 24(%rsp)
    jz 2f
    // From a program: the thread's own stack is free, so move there and go on like any other trap.
    swapgs
    apart trap_apart
    entry_fence
    movq %rax, %gs:56
trap_to_thread:
    movq %rsp, %rax
    movq %gs:48, %rsp
    pushq 48(%rax)
    pushq 40(%rax)
    pushq 32(%rax)
    pushq 24(%rax)
    pushq 16(%rax)
    pushq 8(%rax)
    pushq (%rax)
    movq %gs:56, %rax
    jmp trap_on_stack
2:
    push_registers
    cld
    user_close
    apart nested_apart
nested:
    movl $0xc0000101, %ecx
    rdmsr
    shlq $32, %rdx
    orq %rax, %rdx
    movq %rdx, %r12                 // the %gs base to put back
    movq %rsp, %rbx
    orq $4095, %rbx
    movq -7(%rbx), %rax
    movq %rax, %rdx
    shrq $32, %rdx
    wrmsr
    movq %rsp, %rdi
    movq %rsp, %rbx
    xorl %ebp, %ebp
    andq $-16, %rsp
    call bn_trap
    movq %rbx, %rsp
    movl $0xc0000101, %ecx
    movq %r12, %rax
    movq %r12, %rdx
    shrq $32, %rdx
    wrmsr
    apart nested_back
nested_out:
    pop_registers
    addq $16, %rsp
    iretq

// ---- system calls. Builds the same frame as a trap, with vector 256 and the call number as the error.

    .balign 64
    .globl k_syscall
k_syscall:
    swapgs
    movq %rsp, %gs:56               // C_USER_SP
    apart syscall_apart
syscall_in:
    movq %gs:48, %rsp               // C_STACK
    pushq $0x23
    pushq %gs:56
    pushq %r11
    pushq $0x2b
    pushq %rcx
    pushq %rax
    pushq $256
    push_registers
    after_entry
    movq %rsp, %rdi
    movq %rsp, %rbx
    xorl %ebp, %ebp
    sti
    call bn_syscall
    cli
    movq %rbx, %rsp
    // The short way out needs an address below the hole, or SYSRET faults in kernel mode with the user's
    // stack. A handler that changed the frame for good sets another vector.
    movq 136(%rsp), %rcx
    shrq $47, %rcx
    jnz trap_leave
    cmpq $256, 120(%rsp)
    jne trap_leave
    before_exit
    pop_registers
    movq 16(%rsp), %rcx
    movq 32(%rsp), %r11
    apart sysret_apart
    movq 40(%rsp), %rsp
    swapgs
    sysretq

// Where programs have their own tables. %gs is the kernel's in all of these, and interrupts are off.
//
// 1088 is C_KERNEL_TABLES, 1096 C_PROGRAM_TABLES, 1104 C_PROGRAM_KEEP, 1112 C_ENTRY_STACK, 1120 C_ENTRY_ROOM.
    .macro to_program
    movq %gs:1096, %rax
    movq %rax, %cr3
    movq %gs:1104, %rax
    movq %rax, %gs:1096
    .endm

// From a program, on the entry stack or one of the four: to the kernel's tables, and then the frame to the thread's stack.
trap_apart:
    entry_fence
    movq %rax, %gs:56
    movq %gs:1088, %rax
    movq %rax, %cr3
    jmp trap_to_thread

syscall_apart:
    movq %gs:1088, %rsp             // free here: the program's is kept
    movq %rsp, %cr3
    jmp syscall_in

// Back with sysret: %rcx and %r11 are set, the rest is in the frame. The thread's stack is gone with the tables.
sysret_apart:
    movq %rax, %gs:1120
    movq 40(%rsp), %rax
    movq %rax, %gs:56
    to_program
    movq %gs:1120, %rax
    movq %gs:56, %rsp
    swapgs
    sysretq

// Back with iretq: it reads its frame after the switch, so that goes to the entry stack first.
leave_apart:
    movq %rax, %gs:1120
    movq %rsp, %rax
    movq %gs:1112, %rsp
    pushq 48(%rax)
    pushq 40(%rax)
    pushq 32(%rax)
    pushq 24(%rax)
    pushq 16(%rax)
    to_program
    movq %gs:1120, %rax
    swapgs
    iretq

// An NMI and its like, out of the kernel or out of the code above: on which tables, only %cr3 knows. The kernel's own
// are in the second last word of the stack.
nested_apart:
    movq %cr3, %r13
    movq %rsp, %rax
    orq $4095, %rax
    movq -15(%rax), %rax
    movq %rax, %cr3
    jmp nested
nested_back:
    movq %r13, %cr3
    jmp nested_out

    .balign 4096
k_entry_end:
    .text

// bn_user_enter(frame): start running a user program from a frame.
    .globl bn_user_enter
bn_user_enter:
    cli
    movq %rdi, %rsp
    jmp trap_leave

// bn_thread_switch(save, next, off): put this thread aside and go on with another. `save` is where its stack pointer
// goes, `next` is the other's. Once this stack is no longer in use, the word at `off` becomes 0, and any processor
// may run the thread.
    .globl bn_thread_switch, k_thread_start
    .balign 16
bn_thread_switch:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, (%rdi)
    movq %rsi, %rsp
    movl $0, (%rdx)
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret
// A new thread's first return comes here, with what it runs in %rbx and %r12.
k_thread_start:
    movq %rbx, %rdi
    movq %r12, %rsi
    xorl %ebp, %ebp
    pushq $0
    pushq $0
    call bn_thread
    ud2

// bn_stack_switch(top, entry, arg): go on in entry(arg) on another stack, for good.
    .globl bn_stack_switch
bn_stack_switch:
    movq %rdi, %rsp
    movq %rdx, %rdi
    xorl %ebp, %ebp
    pushq $0
    jmpq *%rsi

// ---- the only instructions that touch user memory. A fault inside that can't be served goes on at
// k_user_copy_fix. Both return how many bytes were left.

    .balign 16
    .globl bn_user_copy, bn_user_zero, bn_user_cas, k_user_copy, k_user_copy_end, k_user_copy_fix
k_user_copy:
bn_user_copy:
    movq %rdx, %rcx
    user_open
    rep movsb
    user_close
    movq %rcx, %rax
    ret
bn_user_zero:
    movq %rsi, %rcx
    xorl %eax, %eax
    user_open
    rep stosb
    user_close
    movq %rcx, %rax
    ret
// Compare and swap a 32-bit word: returns what was there, or 1 << 32 after a fault, which k_user_copy_fix takes from rcx.
bn_user_cas:
    movl %esi, %eax
    movabsq $0x100000000, %rcx
    user_open
    lock cmpxchgl %edx, (%rdi)
    user_close
    movl %eax, %eax
    ret
k_user_copy_end:
k_user_copy_fix:
    user_close
    movq %rcx, %rax
    ret

// ---- what Blood's compiler calls when a check fails: (site, index, length), then the kind

    .macro blood_trap name, kind
    .globl __blood_trap_\name
    .hidden __blood_trap_\name
__blood_trap_\name:
    movl $\kind, %ecx
    jmp bn_blood_trap
    .endm
    blood_trap bounds, 1
    blood_trap bounds_check, 1
    blood_trap integer_overflow, 2
    blood_trap overflow_among, 3
    blood_trap division_by_zero, 4
    blood_trap shift_out_of_bounds, 5
    blood_trap assertion_failed, 6
    blood_trap requires_violation, 7
    blood_trap ensures_violation, 8
    blood_trap utf8_boundary, 9
    blood_trap arena_out_of_memory, 10
    blood_trap empty_read, 11

// ---- memory functions LLVM may call for any loop or copy

    .globl memcpy, memmove, memset, memcmp, bcmp
    .balign 16
memmove:
    movq %rdi, %rax
    subq %rsi, %rax
    cmpq %rdx, %rax
    jb 1f                           // the destination starts inside the source
memcpy:
    movq %rdi, %rax
    movq %rdx, %rcx
    rep movsb
    ret
1:  movq %rdi, %rax
    leaq -1(%rdi,%rdx), %rdi
    leaq -1(%rsi,%rdx), %rsi
    movq %rdx, %rcx
    std
    rep movsb
    cld
    ret
    .balign 16
memset:
    movq %rdi, %r8
    movl %esi, %eax
    movq %rdx, %rcx
    rep stosb
    movq %r8, %rax
    ret
    .balign 16
memcmp:
bcmp:
    xorl %eax, %eax
    xorl %ecx, %ecx
1:  cmpq %rdx, %rcx
    je 2f
    movzbl (%rdi,%rcx), %eax
    movzbl (%rsi,%rcx), %r8d
    incq %rcx
    subl %r8d, %eax
    je 1b
2:  ret

    .section .rodata
    .balign 8
boot_gdt:
    .quad 0, 0x00af9a000000ffff, 0x00cf92000000ffff
boot_gdt_ptr:
    .word 23
    .long PHYS(boot_gdt)
boot_gdt_ptr64:
    .word 23
    .quad boot_gdt

    .bss
    .balign 4096
    .globl k_boot_pml4, k_boot_stack_top, k_vars, k_metal
k_boot_pml4: .skip 4096
k_boot_pdpt: .skip 4096
k_boot_pd:   .skip 4096
             .skip 16384
k_boot_stack_top:
    .balign 4096
k_vars:      .skip 8192             // the kernel's globals, laid out in kernel/layout.blood
k_metal:     .skip 4096             // the same for real machines, laid out in metal/state.blood

    .section .note.GNU-stack, "", @progbits
