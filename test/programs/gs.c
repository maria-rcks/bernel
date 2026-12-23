// Points %gs at a kernel address and goes on: calls, faults and timer interrupts must still work, and %gs must stay.
#include <stdio.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
static unsigned long get(void) { unsigned long v; __asm__ volatile("rdgsbase %0" : "=r"(v)); return v; }
int main(void) {
    unsigned long want = 0xffff800000100000ul;
    __asm__ volatile("wrgsbase %0" : : "r"(want));
    long bad = 0;
    for (int i = 0; i < 300000; i++) {
        if (syscall(SYS_getppid) < 0) bad++;
        if (i % 100 == 0) {
            char *p = mmap(0, 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            *p = 1;
            munmap(p, 4096);
        }
        if (get() != want) bad++;
    }
    printf("gs program done, %ld bad\n", bad);
#ifdef STEP
    // Now a debug trap after every instruction, which enters the kernel on a stack of its own.
    __asm__ volatile("pushfq; orq $0x100, (%rsp); popfq; nop; nop");
    puts("RULE NOT ENFORCED");
#endif
    return 0;
}
