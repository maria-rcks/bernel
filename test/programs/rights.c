// Breaks one memory rule, chosen when it is built, and must die for it. Printing the last line means the rule doesn't hold.
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
static char data[4096] __attribute__((aligned(4096)));
int main(void) {
    char stack[16];
    void (*volatile f)(void) = 0;
#if RULE == 1
    data[0] = 0xc3; f = (void (*)(void))data;
#elif RULE == 2
    stack[0] = 0xc3; f = (void (*)(void))stack;
#elif RULE == 3
    char *p = mmap(0, 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    p[0] = 0xc3; f = (void (*)(void))p;
#elif RULE == 4
    *(volatile char *)main = 1;
#elif RULE == 5
    *(volatile char *)0xffffffff80200000 = 1;
#elif RULE == 6
    (void)*(volatile char *)0xffff800000100000;
#elif RULE == 7
    __asm__ volatile("cli");
#elif RULE == 8
    __asm__ volatile("mov $0x7fffffffffffffff, %rsp; push %rax");
#endif
    if (f) f();
    puts("RULE NOT ENFORCED");
    return 0;
}
