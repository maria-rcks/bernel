// Random system calls with arguments chosen to hurt. The kernel must survive; this program may well not.
#define _GNU_SOURCE
#include <sys/syscall.h>
#include <unistd.h>
static unsigned long s;
static unsigned long draw(void) {
    unsigned long n = (s += 0x9e3779b97f4a7c15ul);
    n = (n ^ (n >> 30)) * 0xbf58476d1ce4e5b9ul;
    n = (n ^ (n >> 27)) * 0x94d049bb133111ebul;
    return n ^ (n >> 31);
}
static char room[1 << 17];
static unsigned long pick(void) {
    unsigned long r = draw(), v = r >> 8;
    switch (r & 15) {
    case 0: return 0;
    case 1: return -(v & 0xffff);
    case 2: return 1ul << (v & 63);
    case 3: return (1ul << (v & 63)) - 1;
    case 4: return 0x7ffffffff000ul - (v & 0x1fff);
    case 5: return 0xffff800000000000ul + (v & 0xffffff);
    case 6: return (unsigned long)room + (v & 8191);
    case 7: return 0x20000000 + (v & 0xff) * 4096;
    case 8: return 0x20000000 + (v & 0xfffff);
    case 9: return (v & 0xff) * 4096;
    // Not this stack: a call that writes there would change the loop counter.
    case 10: return (unsigned long)room + (v & 0xffff);
    case 11: return draw();
    default: return v & 0x3f;
    }
}
int main(void) {
    unsigned lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    s = (unsigned long)hi << 32 | lo;
    int i;
    for (i = 0; i < 20000; i++) {
        long n = draw() % 340;
        // Not the ones that end this program, stop the machine or fill the console.
        if (n == SYS_exit || n == SYS_exit_group || n == SYS_reboot) continue;
        // Nor those that may rightly wait forever.
        if (n == SYS_nanosleep || n == SYS_clock_nanosleep || n == SYS_pipe) continue;
        unsigned long a = pick(), b = pick(), c = pick();
        // Mostly leave this program's own memory alone, or it dies on the first few calls.
        if ((n == SYS_munmap || n == SYS_mprotect || n == SYS_mmap) && a - 0x20000000 > 0x1000000 && draw() & 63) a = 0x20000000 + (a & 0xfffff);
        if (n == SYS_write || n == SYS_writev) a = 77;
        if (n == SYS_pipe2) b |= 04000;
        if (n == SYS_mmap && (draw() & 3)) syscall(n, a, b, c, 0x22 | (draw() & 0x10), -1, 0);
        else syscall(n, a, b, c, pick(), pick(), pick());
    }
    return 0;
}
