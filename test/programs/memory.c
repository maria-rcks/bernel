// Prints what the memory calls answer. The output must be the same on Linux, byte for byte, so it names no address.
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <pthread.h>
#include <sys/wait.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <termios.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static long same(void *p, void *want) { return p == want ? 1 : p == MAP_FAILED ? -1 : 0; }
// musl's sbrk only answers 0, so this asks the kernel.
static char *move(char *to) { return (char *)syscall(SYS_brk, to); }
// A program with much memory forks: who writes, unmaps, protects or moves a part of it must not change what others see.
#define BIG (9l << 20)
#define STEP 4096
static char *much; static void *writes(void *a) { for (long i = (long)a * STEP; i < BIG; i += 4 * STEP) much[i + 1] = 9; return 0; }
static long wrong(char *p, long from, long to, int add) { long n = 0; for (long i = from; i < to; i += STEP) n += p[i] != (char)(i / STEP + add); return n; }
static long part(int what) {
    long a = 3l << 20, b = 6l << 20, n = 0; pthread_t t[4]; int s;
    if (what == 0) { for (long i = 0; i < BIG; i += STEP) much[i]++; return wrong(much, 0, BIG, 1); }
    if (what == 1) { n = mprotect(much + a, b - a, PROT_READ); n += read(-1, 0, 0) != -1; mprotect(much + a, b - a, PROT_READ | PROT_WRITE); for (long i = a; i < b; i += STEP) much[i]++; return n + wrong(much, 0, a, 0) + wrong(much, a, b, 1) + wrong(much, b, BIG, 0); }
    if (what == 2) { n = munmap(much + a, b - a); n += mmap(much + a, b - a, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != much + a; for (long i = a; i < b; i++) n += much[i] != 0; return n + wrong(much, 0, a, 0) + wrong(much, b, BIG, 0); }
    if (what == 3) { n = madvise(much + a, b - a, MADV_DONTNEED); for (long i = a; i < b; i += STEP) n += much[i] != 0; return n + wrong(much, 0, a, 0) + wrong(much, b, BIG, 0); }
    if (what == 4) { char *p = mremap(much, BIG, 2 * BIG, MREMAP_MAYMOVE); for (long i = BIG; i < 2 * BIG; i += STEP) n += p[i] != 0; p[5] = 1; return n + wrong(p, 0, BIG, 0); }
    if (what == 5) { for (long i = 0; i < 4; i++) pthread_create(t + i, 0, writes, (void *)i); for (int i = 0; i < 4; i++) pthread_join(t[i], 0); for (long i = 0; i < BIG; i += STEP) n += much[i + 1] != 9; return n + wrong(much, 0, BIG, 0); }
    if (what == 6) { int p = fork(); if (!p) { for (long i = 0; i < BIG; i += 3 * STEP) much[i] = 77; _exit(0); } for (long i = 0; i < BIG; i += STEP) much[i] += 2; waitpid(p, &s, 0); return s + wrong(much, 0, BIG, 2); }
    int p = fork(); if (!p) { mprotect(much + a, b - a, PROT_NONE); int q = fork(); if (!q) { mprotect(much + a, b - a, PROT_READ); _exit(wrong(much, 0, BIG, 0) != 0); } waitpid(q, &s, 0); much[a - 1] = 1; _exit(s != 0); } waitpid(p, &s, 0); return s + wrong(much, 0, BIG, 0);
}
static void forks(void) {
    int s, go[2]; char c; much = mmap(0, BIG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); for (long i = 0; i < BIG; i += STEP) much[i] = i / STEP;
    for (int w = 0; w < 8; w++) { fflush(stdout); int p = fork(); if (!p) _exit(part(w) != 0); waitpid(p, &s, 0); printf("a child with much memory, %d: %d, its maker's: %ld\n", w, s, wrong(much, 0, BIG, 0)); }
    // And the other way: the child must not see what its maker writes later.
    fflush(stdout); pipe(go); int p = fork(); if (!p) { read(go[0], &c, 1); _exit(wrong(much, 0, BIG, 0) != 0); } for (long i = 0; i < BIG; i += STEP) much[i]++; munmap(much + (2 << 20), 2 << 20); write(go[1], "g", 1), waitpid(p, &s, 0), printf("the maker writes: %d\n", s);
    munmap(much, BIG);
}
int main(void) {
    setvbuf(stdout, 0, _IONBF, 0);
    int rw = PROT_READ | PROT_WRITE, pa = MAP_PRIVATE | MAP_ANONYMOUS;
    char *base = (char *)0x20000000;
    say("fixed", same(mmap(base, 0x10000, rw, pa | MAP_FIXED, -1, 0), base));
    for (int i = 0; i < 16; i++) base[i * 4096] = i;
    say("noreplace over it", same(mmap(base + 0x4000, 0x1000, rw, pa | MAP_FIXED_NOREPLACE, -1, 0), base));
    say("unmap the middle", munmap(base + 0x4000, 0x2000));
    say("unmap it again", munmap(base + 0x4000, 0x2000));
    say("protect over a hole", mprotect(base, 0x10000, PROT_READ));
    say("protect one page", mprotect(base + 0x1000, 100, PROT_READ));
    say("contents stay", base[0x1000] + base[0x6000] * 100);
    say("write a protected page out", write(1, base + 0x1000, 0));
    say("map over all of it", same(mmap(base, 0x10000, rw, pa | MAP_FIXED, -1, 0), base));
    long sum = 0;
    for (int i = 0; i < 0x10000; i++) sum += base[i];
    say("new memory is zero", sum);
    say("no rights", mprotect(base, 0x1000, PROT_NONE));
    say("write from there", write(1, base, 10));
    say("rights back", mprotect(base, 0x1000, rw));
    base[5] = 7;
    say("and it works", base[5]);
    say("length 0", same(mmap(0, 0, rw, pa, -1, 0), 0));
    say("unmap length 0", munmap(base, 0));
    say("unmap misaligned", munmap(base + 1, 4096));
    say("protect misaligned", mprotect(base + 1, 4096, rw));
    say("protect length 0", mprotect(base, 0, rw));
    say("neither shared nor private", same(mmap(0, 4096, rw, MAP_ANONYMOUS, -1, 0), 0));
    say("too long", same(mmap(0, 1UL << 48, rw, pa, -1, 0), 0));
    say("unmap wrapping", munmap(base, -4096UL));
    say("unmap kernel memory", munmap((void *)0xffff800000000000, 4096));
    say("write from kernel memory", write(1, (void *)0xffff800000000000, 10));
    say("write from nowhere", write(1, (void *)8, 10));
    say("bad descriptor", write(77, "x", 1));
    struct iovec v[3] = {{"one ", 4}, {0, 0}, {"two\n", 4}};
    say("writev", writev(1, v, 3));
    say("writev count", writev(1, v, -1));
    // A write that runs into a hole writes what is there.
    mmap(base, 0x2000, rw, pa | MAP_FIXED, -1, 0);
    munmap(base + 0x1000, 0x1000);
    memset(base, '.', 0x1000);
    base[0x1000 - 1] = '\n';
    say("write into a hole", write(1, base + 0x1000 - 16, 32));
    char *a = mmap(0, 0x5000, rw, pa, -1, 0), *b = mmap(0, 0x3000, rw, pa, -1, 0);
    say("two maps apart", b + 0x3000 <= a || a + 0x5000 <= b);
    char *now = (char *)(((long)move(0) + 4095) & -4096);
    move(now);
    say("brk up", move(now + 0x3000) == now + 0x3000);
    now[0x2fff] = 1;
    say("brk down", move(now) == now);
    say("brk below its start", move((char *)4096) == now);
    say("brk up again", move(now + 0x3000) == now + 0x3000);
    say("and zero", now[0x2fff]);
    char *big = mmap(0, 64 << 20, rw, pa, -1, 0);
    sum = 0;
    for (long i = 0; i < 64 << 20; i += 4096) { big[i] = i >> 12; sum += big[i]; }
    say("64 MiB", sum);
    say("unmap it", munmap(big, 64 << 20));
    forks();
    // There before it is touched.
    unsigned char in[8]; char *k = mmap(0, 32768, rw, pa, -1, 0); say("lock", mlock(k, 32768)), mincore(k, 32768, in), say("all there", in[0] & in[3] & in[7] & 1), say("zero", k[100] + k[32767]), say("unlock", munlock(k + 100, 5000)), say("lock nothing", mlock(k, 0)); munmap(k + 8192, 4096); say("with a hole", mlock(k, 32768)), say("unlock a hole", munlock(k, 32768)), mprotect(k, 4096, PROT_NONE), say("no rights", mlock(k, 4096)), say("beyond the end", mlock((void *)-4096l, 8192));
    say("locked later", syscall(SYS_mlock2, k + 4096, 4096, 1)), say("mlock2 strangely", syscall(SYS_mlock2, k + 4096, 4096, 6)), say("everything", mlockall(MCL_CURRENT)), say("nothing", mlockall(0)), say("strangely", mlockall(99)), say("and back", munlockall());
    k = mmap(0, 20480, rw, pa, -1, 0), k[4096] = 1, in[0] = in[1] = in[2] = 9, say("look", mincore(k, 9000, in)), printf("%d%d%d\n", in[0], in[1], in[2]), say("not at a page", mincore(k + 1, 4096, in)), say("nowhere to say it", mincore(k, 4096, (void *)8)), munmap(k + 8192, 4096), say("look at a hole", mincore(k, 20480, in)), munmap(k, 20480), say("look at nothing", mincore(k, 4096, in));
    k = mmap(0, 16384, rw, pa, -1, 0), say("fill", madvise(k, 16384, 23)), mincore(k, 16384, in), say("there", in[0] & in[3] & 1), mprotect(k, 4096, PROT_READ), say("fill to read", madvise(k, 16384, 22)), say("to write", madvise(k, 16384, 23) != 0), say("not at a page", madvise(k + 1, 4096, 22)), munmap(k, 16384), say("where nothing is", madvise(k, 4096, 22));
    say("no such call", syscall(999));
    say("arch_prctl", syscall(SYS_arch_prctl, 0x7777, 0));
    // Linux drops what the serial port still holds when its first program ends.
    tcdrain(1);
    return 0;
}
