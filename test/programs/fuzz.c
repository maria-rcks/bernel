// Random system calls with arguments chosen to hurt. The kernel must survive; this program may well not.
#define _GNU_SOURCE
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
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
static struct timespec soon = {0, 1000};
// What a terminal can be asked. FIONBIO isn't here: a terminal that waits after all would keep this program forever.
static const unsigned long asks[] = {
    0x5401, 0x5402, 0x5403, 0x5404, 0x802c542a, 0x402c542b, 0x402c542c, 0x402c542d, 0x5409, 0x540a, 0x540b, 0x540c, 0x540d, 0x540e, 0x540f,
    0x5410, 0x5411, 0x5413, 0x5414, 0x541b, 0x5422, 0x5425, 0x5429, 0x80045430, 0x40045431, 0x80045439,
};
int main(void) {
    unsigned lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    s = (unsigned long)hi << 32 | lo;
    // A pseudoterminal to break, with both its sides, instead of the console: nobody types there, and the log is on it.
    if (access("/dev/ptmx", F_OK)) mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0);
    if (access("/dev/pts/ptmx", F_OK)) mount("pts", "/dev/pts", "devpts", 0, 0);
    int null = open("/dev/null", O_RDWR);
    dup2(null, 0), dup2(null, 1), dup2(null, 2);
    int zero = 0, n = 0, master = open("/dev/ptmx", O_RDWR | O_NONBLOCK | O_NOCTTY);
    char name[] = "/dev/pts/000";
    ioctl(master, TIOCSPTLCK, &zero), ioctl(master, TIOCGPTN, &n);
    if (n < 10) name[9] = '0' + n, name[10] = 0; else if (n < 100) name[9] = '0' + n / 10, name[10] = '0' + n % 10, name[11] = 0; else name[9] = '0' + n / 100, name[10] = '0' + n / 10 % 10, name[11] = '0' + n % 10;
    if (draw() & 1) setsid();
    open(name, O_RDWR | O_NONBLOCK);
    int i;
    for (i = 0; i < 20000; i++) {
        long n = draw() % 340;
        // Not the ones that end this program, stop the machine or fill the console.
        if (n == SYS_exit || n == SYS_exit_group || n == SYS_reboot) continue;
        // Nor those that may rightly wait forever.
        if (n == SYS_nanosleep || n == SYS_clock_nanosleep || n == SYS_pipe || n == SYS_pause || n == SYS_rt_sigsuspend) continue;
        // Nor make copies of this program without end: one now and then, which ends at once.
        if (n == SYS_clone || n == SYS_vfork) continue;
        if (n == SYS_fork) { if (i % 16 == 0 && !syscall(n)) syscall(SYS_exit_group, 0); continue; }
        unsigned long a = pick(), b = pick(), c = pick();
        // Mostly leave this program's own memory alone, or it dies on the first few calls.
        if ((n == SYS_munmap || n == SYS_mprotect || n == SYS_mmap) && a - 0x20000000 > 0x1000000 && draw() & 63) a = 0x20000000 + (a & 0xfffff);
        if (n == SYS_write || n == SYS_writev) a = master < 0 || draw() & 1 ? 77 : master + (draw() & 1);
        if (n == SYS_ioctl) { a = master >= 0 && draw() & 3 ? master + (draw() & 1) : a; if (draw() & 7) b = asks[draw() % (sizeof asks / sizeof *asks)]; }
        if (n == SYS_pipe2) b |= 04000;
        if (n == SYS_wait4) c |= 1;
        // A pipe that waits after all would keep this program forever.
        if (n == SYS_fcntl && (b & 0xffffffff) == 4) continue;
        // A random handler for a signal that comes, or a random stack for it, ends this program: rarely.
        if ((n == SYS_rt_sigaction || n == SYS_sigaltstack || n == SYS_arch_prctl || n == SYS_rt_sigreturn) && draw() & 1023) b = 0, a = n == SYS_sigaltstack ? 0 : a & 63, n = n == SYS_rt_sigreturn ? SYS_getpid : n;
        if (n == SYS_poll) c &= 1;
        if (n == SYS_ppoll) c = (unsigned long)&soon;
        // Signals that do nothing, or don't exist.
        if (n == SYS_kill || n == SYS_tkill) b = draw() & 1 ? 0 : 17;
        if (n == SYS_tgkill) c = draw() & 1 ? 17 : 65 + (c & 0xffff);
        if (n == SYS_futex) { syscall(n, a, b, c, ((b & 127) == 0 || (b & 127) == 9) ? (unsigned long)&soon : pick(), pick(), pick()); continue; }
        if (n == SYS_mmap && (draw() & 3)) syscall(n, a, b, c, 0x22 | (draw() & 0x10), -1, 0);
        else syscall(n, a, b, c, pick(), pick(), pick());
    }
    return 0;
}
