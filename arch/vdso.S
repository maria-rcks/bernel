// The one page of code the kernel gives every program, so that asking for the time needs no way into the kernel. The C
// library finds it by the auxiliary value AT_SYSINFO_EHDR and reads it like any other shared library.
//
// The same page holds the three numbers the time comes from. kernel/vdso.blood fills them in, and nanos() in
// kernel/apic.blood does the same sums, so both ways to ask agree to the nanosecond.

    .text
    .globl __vdso_clock_gettime, __vdso_gettimeofday, __vdso_time

// %rax = nanoseconds since the boot. Changes %rdx.
    .macro nanos
    lfence                          // or it is read before what comes first in the program is done
    rdtsc
    shlq $32, %rdx
    orq %rdx, %rax
    subq boot_ticks(%rip), %rax
    shlq $4, %rax                   // the factor has 60 bits after the point, and now the upper half is the answer
    mulq factor(%rip)
    movq %rdx, %rax
    .endm

// %rdx = %rax / 1,000,000,000, and %rax = the rest. Changes %rcx.
    .macro seconds
    movq %rax, %rcx
    shrq $9, %rax
    movabsq $0x44b82fa09b5a53, %rdx
    mulq %rdx
    shrq $11, %rdx
    imulq $1000000000, %rdx, %rax
    subq %rax, %rcx
    movq %rcx, %rax
    .endm

// int clock_gettime(clockid_t clock, struct timespec *to)
    .balign 64
    .type __vdso_clock_gettime, @function
__vdso_clock_gettime:
    .cfi_startproc
    cmpl $11, %edi
    ja 2f
    movl $0x8f3, %eax               // 0, 1, 4 to 7 and 11. The others count processor time or can wake the machine.
    btl %edi, %eax
    jnc 2f
    nanos
    movl $0x821, %ecx               // 0, 5 and 11 tell the time of day.
    btl %edi, %ecx
    jnc 1f
    addq wall(%rip), %rax
1:  seconds
    movq %rdx, (%rsi)
    movq %rax, 8(%rsi)
    xorl %eax, %eax
    ret
2:  movl $228, %eax
    syscall
    ret
    .cfi_endproc
    .size __vdso_clock_gettime, . - __vdso_clock_gettime

// int gettimeofday(struct timeval *to, struct timezone *zone)
    .balign 32
    .type __vdso_gettimeofday, @function
__vdso_gettimeofday:
    .cfi_startproc
    testq %rdi, %rdi
    jz 1f
    nanos
    addq wall(%rip), %rax
    seconds
    movq %rdx, (%rdi)
    movl %eax, %eax
    imulq $274877907, %rax, %rax    // a thousandth
    shrq $38, %rax
    movq %rax, 8(%rdi)
1:  testq %rsi, %rsi
    jz 2f
    movq $0, (%rsi)
2:  xorl %eax, %eax
    ret
    .cfi_endproc
    .size __vdso_gettimeofday, . - __vdso_gettimeofday

// time_t time(time_t *to)
    .balign 32
    .type __vdso_time, @function
__vdso_time:
    .cfi_startproc
    nanos
    addq wall(%rip), %rax
    seconds
    movq %rdx, %rax
    testq %rdi, %rdi
    jz 1f
    movq %rax, (%rdi)
1:  ret
    .cfi_endproc
    .size __vdso_time, . - __vdso_time

    .section .numbers, "a"
    .hidden boot_ticks, factor, wall
boot_ticks:
    .quad 0
factor:
    .quad 0
wall:
    .quad 0
