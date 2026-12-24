// Files in memory, moving and forgetting memory, and very many areas. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#define P 4096
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static long at(void *p) { return p == MAP_FAILED ? -1 : 1; }
static sigjmp_buf back;
static volatile int code;
static void hit(int s, siginfo_t *i, void *u) { code = i->si_code; siglongjmp(back, s); }
static int touch(volatile char *p, int write) { int s = sigsetjmp(back, 1); if (s) return s * 10 + code; if (write) *p = 1; else (void)*p; return 0; }
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IONBF, 0);
    struct sigaction a = {0};
    a.sa_sigaction = hit, a.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &a, 0), sigaction(SIGBUS, &a, 0);
    char name[32];
    sprintf(name, "/maps-test%d", getpid());
    int f = open(name, O_RDWR | O_CREAT | O_TRUNC, 0644);
    char b[64] = {0};
    for (int i = 0; i < 5; i++) { char page[P]; memset(page, 'a' + i, P); write(f, page, P); }
    write(f, "tail", 4);
    char *s = mmap(0, 8 * P, 3, MAP_SHARED, f, 0), *p = mmap(0, 8 * P, 3, MAP_PRIVATE, f, P);
    printf("read %c %c %c, private from page 1 %c %c\n", s[0], s[P], s[4 * P], p[0], p[3 * P]);
    printf("the end %s, then %d\n", s + 5 * P, s[5 * P + 100]);
    s[10] = 'S', p[10] = 'P';
    pread(f, b, 3, 9), printf("file sees the shared write: %.3s\n", b);
    pread(f, b, 3, P + 9), printf("not the private one: %.3s\n", b);
    pwrite(f, "NEW", 3, 2 * P);
    printf("maps see a write: %.3s, private page not copied yet %.3s\n", s + 2 * P, p + P);
    pwrite(f, "NEW", 3, P + 20);
    printf("copied page keeps its own: %.3s\n", p + 20);
    printf("past the end: read %d, write %d\n", touch(s + 6 * P, 0), touch(s + 7 * P, 1));
    say("cut short", ftruncate(f, P + 5));
    printf("gone: %d, rest of the last page %d, private copy stays %c\n", touch(s + 2 * P, 0), s[P + 6], p[10]);
    say("grow again", ftruncate(f, 6 * P));
    printf("zero now: %d %d\n", s[2 * P], touch(s + 5 * P, 1));
    pread(f, b, 1, 5 * P), printf("written: %d\n", b[0]);
    int st, pid = fork();
    if (!pid) { s[0] = 'C', p[10] = 'C'; _exit(0); }
    waitpid(pid, &st, 0), printf("child wrote shared %c, private %c\n", s[0], p[10]);
    say("sync", msync(s, 8 * P, MS_SYNC));
    say("sync misaligned", msync(s + 1, P, MS_SYNC));
    say("close", close(f));
    printf("map outlives it: %c\n", s[0]);
    f = open(name, O_RDONLY);
    say("shared for writing, read-only file", at(mmap(0, P, 3, MAP_SHARED, f, 0)));
    char *r = mmap(0, P, 1, MAP_SHARED, f, 0);
    say("then ask for it later", mprotect(r, P, 3));
    say("private is fine", at(mmap(0, P, 3, MAP_PRIVATE, f, 0)));
    say("odd offset", at(mmap(0, P, 1, MAP_PRIVATE, f, 5)));
    say("write to a map without the right", touch(r, 1));
    int d = open("/", O_RDONLY);
    say("a directory", at(mmap(0, P, 1, MAP_PRIVATE, d, 0)));
    int pp[2];
    pipe(pp), say("a pipe", at(mmap(0, P, 1, MAP_PRIVATE, pp[0], 0)));
    say("no such descriptor", at(mmap(0, P, 1, MAP_PRIVATE, 99, 0)));
    // write() from a map of the same file, and read() into one.
    int g = open(name, O_RDWR);
    char *m = mmap(0, 6 * P, 3, MAP_SHARED, g, 0);
    memcpy(m, "0123456789", 10);
    // Not over itself: what comes out then depends on how the processor copies.
    say("write a file from its own map", pwrite(g, m, 10, 10));
    pread(g, b, 20, 0), printf("%.20s\n", b);
    say("read a file into its own map", pread(g, m + P, 13, 0));
    printf("%.13s\n", m + P);

    char *x = mmap(0, 4 * P, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    for (int i = 0; i < 4; i++) x[i * P] = '1' + i;
    char *y = mremap(x, 4 * P, 64 * P, MREMAP_MAYMOVE);
    printf("bigger: %c %c %c %c %d\n", y[0], y[P], y[2 * P], y[3 * P], y[4 * P] + y[63 * P]);
    char *z = mremap(y, 64 * P, 2 * P, 0);
    printf("smaller: %d %c, rest %d\n", z == y, z[P], touch(z + 2 * P, 0));
    char *to = (char *)0x30000000;
    z = mremap(z, 2 * P, 3 * P, MREMAP_MAYMOVE | MREMAP_FIXED, to);
    printf("there: %d %c %d, old place %d\n", z == to, z[P], z[2 * P], touch(y, 0));
    say("onto itself", at(mremap(z, 3 * P, 3 * P, MREMAP_MAYMOVE | MREMAP_FIXED, z + P)));
    say("what isn't there", at(mremap((char *)0x50000000, P, 2 * P, MREMAP_MAYMOVE)));
    // The map ends at the file's end, so it can grow with the file.
    ftruncate(g, 12 * P), pwrite(g, "far", 3, 10 * P);
    m = mremap(m, 6 * P, 12 * P, MREMAP_MAYMOVE);
    printf("a file's map grows: %.3s\n", m + 10 * P);
    z[0] = 'Z';
    say("forget", madvise(z, P, MADV_DONTNEED));
    printf("zero: %d, neighbour %c\n", z[0], z[P]);
    p[10] = 'Q', madvise(p, P, MADV_DONTNEED);
    printf("a file's page comes back: %d\n", p[10]);
    say("forget a hole", madvise((void *)0x50000000, P, MADV_DONTNEED));
    say("strange advice", madvise(z, P, 999));

    // Every second page with other rights: an area each.
    enum { N = 8000 };
    char *many = mmap(0, N * P, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    long bad = 0, sum = 0;
    for (int i = 0; i < N; i++) many[i * (long)P] = i % 100;
    for (int i = 0; i < N; i += 2) bad += mprotect(many + i * (long)P, P, 1) != 0;
    for (int i = 0; i < N; i++) sum += many[i * (long)P];
    printf("many areas: %ld %ld, rights %d %d\n", bad, sum, touch(many + 4000L * P, 1), touch(many + 4001L * P, 1));
    if (!(pid = fork())) { long s2 = 0; for (int i = 0; i < N; i++) s2 += many[i * (long)P]; _exit(s2 > sum - 100 ? 0 : 1); }
    waitpid(pid, &st, 0), printf("a child has them %d\n", WEXITSTATUS(st));
    say("give all back", munmap(many, N * (long)P));

    // Places a program chooses itself, all over the addresses. What is given back must not leave anything behind.
    struct sysinfo before, after; long wrong = 0; srandom(7), sysinfo(&before);
    for (int i = 0; i < 6000; i++) {
        long to = ((random() << 16) ^ random()) & 0x3ffffff00000; char *q = mmap((void *)to, 64 * P, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (q == MAP_FAILED) { wrong++; continue; } q[0] = q[50 * P] = 1, wrong += munmap(q, 64 * P) != 0;
    }
    sysinfo(&after); long less = (long)(before.freeram - after.freeram) / (1 << 20);
    printf("6000 places all over: wrong %ld, memory gone %s\n", wrong, less < 12 ? "none" : "some"); if (less >= 12) printf("  %ld MiB\n", less);
    // Neighbours, close to where one table ends and the next begins: what goes must not take others with it.
    char *base = (char *)0x100000000000 - 8 * P, *have[64] = {0}; int len[64], mark[64];
    for (int i = 0; i < 20000; i++) {
        int k = random() % 64; long gap = k < 32 ? k * 4L * P : (k < 48 ? (1L << 21) * (k - 30) - 2 * P : (1L << 30) * (k - 47) - 2 * P);
        if (have[k]) { for (int j = 0; j < len[k]; j++) wrong += have[k][j * P] != (char)(mark[k] + j); wrong += munmap(have[k], len[k] * P) != 0, have[k] = 0; continue; }
        len[k] = 1 + random() % 4, mark[k] = random(), have[k] = mmap(base + gap, len[k] * P, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (have[k] != base + gap) { wrong++, have[k] = 0; continue; }
        for (int j = 0; j < len[k]; j++) wrong += have[k][j * P] != 0, have[k][j * P] = mark[k] + j;
        if (i % 500 == 0) { if (!(pid = fork())) { int w = 0; for (int n = 0; n < 64; n++) if (have[n]) { for (int j = 0; j < len[n]; j++) w += have[n][j * P] != (char)(mark[n] + j); if (n % 2) munmap(have[n], len[n] * P); else have[n][0]++; } _exit(w != 0); } waitpid(pid, &st, 0), wrong += st != 0; }
    }
    printf("neighbours come and go: wrong %ld\n", wrong);
    unlink(name), tcdrain(1);
    return 0;
}
