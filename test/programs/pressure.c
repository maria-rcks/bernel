// A control group at its limit works with a file on a disk that is three times as large, while a group beside it keeps all it
// has. Every byte is checked, also of pages that were changed through a mapping and had to be written to make room. Wants an
// empty ext4 on /dev/vda. Prints the same on Linux.
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#define G "/sys/fs/cgroup"
#define PAGES 15360l
// So many at random: on Linux each is a request of its own.
#define SOME 4096
#define WORDS 512
static int put(const char *p, const char *w) { int f = open(p, O_WRONLY); if (f < 0) return -1; int r = write(f, w, strlen(w)); close(f); return r; }
static char *get(const char *p) { static char b[8192]; int f = open(p, O_RDONLY); long n = f < 0 ? 0 : read(f, b, sizeof b - 1); b[n < 0 ? 0 : n] = 0; close(f); return b; }
static long after(const char *p, const char *key) { char *c = strstr(get(p), key); return c ? atol(c + strlen(key)) : -1; }
// What word `i` of page `p` must be after `round` changes of it.
static uint64_t word(long p, int i, int round) { uint64_t x = (p * WORDS + i) * 0x9e3779b97f4a7c15ull + round; return x ^ x >> 29; }
static void fill(uint64_t *b, long p, int round) { for (int i = 0; i < WORDS; i++) b[i] = word(p, i, round); }
static int wrong(const uint64_t *b, long p, int round) { for (int i = 0; i < WORDS; i++) if (b[i] != word(p, i, round)) return 1; return 0; }
// Which pages the third step changes: about every third.
static int changed(long p) { return p * 2654435761u % 3 == 0; }
static long next(long k) { return (k * 20011 + 7) % PAGES; }
static uint64_t b[WORDS];
static int step(const char *what, const char *group, int (*f)(void)) {
    int s; fflush(stdout); int p = fork(); if (!p) { put(group, "0"); long bad = f(); if (bad) printf("WRONG: %ld pages, %s\n", bad, what), fflush(stdout); _exit(bad != 0); }
    waitpid(p, &s, 0); printf("%s: ended with %d, by signal %d\n", what, WEXITSTATUS(s), WIFSIGNALED(s) ? WTERMSIG(s) : 0); return s;
}
static int f = -1; static uint64_t *m;
static void map(int how) { f = open("/d/large", O_RDWR); m = mmap(0, PAGES * 4096, how, MAP_SHARED, f, 0); }
static int writes(void) { long n = 0; f = open("/d/large", O_RDWR | O_CREAT, 0600); for (long p = 0; p < PAGES; p++) fill(b, p, 0), n += write(f, b, 4096) != 4096; return n; }
static int in_order(void) { long n = 0; map(PROT_READ); for (long p = 0; p < PAGES; p++) n += wrong(m + p * WORDS, p, 0); return n; }
static int at_random(void) { long n = 0; map(PROT_READ); for (long k = 0; k < SOME; k++) n += wrong(m + next(k) * WORDS, next(k), 0); return n; }
static int changes(void) { long n = 0; map(PROT_READ | PROT_WRITE); for (long k = 0; k < PAGES; k++) { long p = next(k); if (changed(p)) n += wrong(m + p * WORDS, p, 0), fill(m + p * WORDS, p, 1); } return n; }
static int looks(void) { long n = 0; map(PROT_READ); for (long k = 0; k < SOME; k++) { long p = next(k); n += wrong(m + p * WORDS, p, changed(p)); } return n; }
static int reads(void) { long n = 0; f = open("/d/large", O_RDONLY); for (long p = 0; p < PAGES; p++) n += read(f, b, 4096) != 4096 || wrong(b, p, changed(p)); return n; }
// What is written through a mapping while the page is on its way to the disk must follow it there, also when the mapping is
// gone before it has arrived. Each page is written for a moment that is about as long as the disk needs.
#define LATE 1024
static volatile int stop; static void *syncs(void *a) { while (!stop) fsync(f); return 0; }
static void late(void) {
    static unsigned want[LATE]; int lost = 0; f = open("/d/late", O_RDWR | O_CREAT, 0600); memset(b, 0, 4096); for (int p = 0; p < LATE; p++) write(f, b, 4096); fsync(f);
    for (int round = 0; round < 25; round++) {
        pthread_t t[2]; stop = 0, pthread_create(t, 0, syncs, 0), pthread_create(t + 1, 0, syncs, 0);
        for (int p = 0; p < LATE; p++) { volatile unsigned *w = mmap(0, 4096, 3, MAP_SHARED, f, p * 4096l); for (int n = rand() % 80000; n >= 0; n--) w[0] = ++want[p]; munmap((void *)w, 4096); }
        stop = 1, pthread_join(t[0], 0), pthread_join(t[1], 0), fsync(f), close(f), umount("/d"), mount("/dev/vda", "/d", "ext4", 0, 0), f = open("/d/late", O_RDWR);
        for (int p = 0; p < LATE; p++) { unsigned v = 0; pread(f, &v, 4, p * 4096l); if (v != want[p]) lost++, want[p] = v; }
    }
    close(f), printf("last writes that didn't get to the disk: %d\n", lost);
}
int main(void) {
    int go[2], said[2], s; char c; long top = 0;
    mkdir("/sys", 0755), mkdir("/dev", 0755), mkdir("/d", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mount("s", "/sys", "sysfs", 0, 0), mount("c", G, "cgroup2", 0, 0);
    if (mount("/dev/vda", "/d", "ext4", 0, 0)) { printf("WRONG: no disk, %s\n", strerror(errno)), tcdrain(1); return 1; }
    late(), put(G "/cgroup.subtree_control", "+memory"), mkdir(G "/tight", 0755), mkdir(G "/beside", 0755), put(G "/tight/memory.max", "20M"), put(G "/tight/memory.swap.max", "0"), pipe(go), pipe(said);
    // The one beside has 32 MiB of its own and a file of 32 MiB that is only cached.
    int other = fork(); if (!other) { put(G "/beside/cgroup.procs", "0"); uint64_t *own = mmap(0, 32 << 20, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); int k = open("/d/other", O_RDWR | O_CREAT, 0600); for (long p = 0; p < 8192; p++) fill(own + p * WORDS, p, 7), fill(b, p, 8), write(k, b, 4096); fsync(k), write(said[1], "s", 1), read(go[0], &c, 1); long n = 0; for (long p = 0; p < 8192; p++) n += wrong(own + p * WORDS, p, 7) + (pread(k, b, 4096, p * 4096) != 4096 || wrong(b, p, 8)); _exit(n != 0); }
    read(said[0], &c, 1); long had = after(G "/beside/memory.stat", "file "), all = atol(get(G "/beside/memory.current"));
    step("writes it", G "/tight/cgroup.procs", writes), step("reads it mapped, in order", G "/tight/cgroup.procs", in_order), step("at random", G "/tight/cgroup.procs", at_random), step("changes a third of it", G "/tight/cgroup.procs", changes), step("looks at it", G "/tight/cgroup.procs", looks), step("reads it", G "/tight/cgroup.procs", reads);
    top = atol(get(G "/tight/memory.peak")); if (top > 21 << 20) printf("WRONG: it held %ld KiB\n", top >> 10); printf("ended for lack of room: %ld\n", after(G "/tight/memory.events", "oom_kill "));
    printf("the one beside still has its file %d and all %d\n", after(G "/beside/memory.stat", "file ") >= had, atol(get(G "/beside/memory.current")) > all - (2 << 20)), write(go[1], "g", 1), waitpid(other, &s, 0), printf("and every byte %d\n", s == 0);
    sync(), printf("umount %d\n", umount("/d")); if (mount("/dev/vda", "/d", "ext4", 0, 0) == 0) step("after mounting it again", G "/tight/cgroup.procs", reads), umount("/d"); puts("done"), tcdrain(1); return 0;
}
