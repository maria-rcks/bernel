// What the kernel costs a program. Each line is the best and the middle of many rounds, in nanoseconds. A row whose
// calls didn't do what they should has no numbers, only "wrong" and its name.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <string.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
static double now(void) { struct timespec t; syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }
static int order(const void *a, const void *b) { double x = *(double *)a, y = *(double *)b; return (x > y) - (x < y); }
#define ROUNDS 41
static int bad;
static volatile int signals;
#define MUST(x) (bad |= !(x))
static void row(const char *name, double *r) {
    qsort(r, ROUNDS, sizeof *r, order);
    if (bad) printf("wrong %s\n", name); else printf("bench %-28s %9.1f %9.1f\n", name, r[0], r[ROUNDS / 2]);
    bad = 0;
}
#define MEASURE(name, count, body) do { double r[ROUNDS]; \
    for (int k = 0; k < ROUNDS; k++) { double t = now(); for (long i = 0; i < (count); i++) { body; } r[k] = (now() - t) / (count); } \
    row(name, r); } while (0)
#define PAGES 2048
static int ping[2], pong[2];
static void *echo(void *a) { char c; while (read(ping[0], &c, 1) == 1) write(pong[1], &c, 1); return 0; }
static void count(int s) { signals++; }
static int fine(int p, int st) { return p > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0; }
static void *idle(void *a) { return a; }
static char block[65536];
// A clock is only right if nobody who has seen a time gets an earlier one. One thread tells its time, and the other asks
// after it has read that.
static volatile long long told; static volatile int over;
static long long asks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ll + t.tv_nsec; }
static void on(int cpu) { unsigned long set[16] = {1ul << cpu}; syscall(SYS_sched_setaffinity, 0, sizeof set, set); } // where a kernel can
static void *tells(void *a) { on(1); while (!over) __atomic_store_n(&told, asks(), __ATOMIC_RELEASE); return 0; }
static long goes_back(void) {
    pthread_t t; long back = 0; unsigned long all[16] = {0}; int can = syscall(SYS_sched_getaffinity, 0, sizeof all, all) > 0;
    over = 0, pthread_create(&t, 0, tells, 0), on(0);
    for (long i = 0; i < 200000; i++) { long long before = __atomic_load_n(&told, __ATOMIC_ACQUIRE); back += asks() < before; }
    over = 1, pthread_join(t, 0); if (can) syscall(SYS_sched_setaffinity, 0, sizeof all, all); return back;
}
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "exit")) return 0;
    int pa = MAP_PRIVATE | MAP_ANONYMOUS;
    struct timespec ts;
    MEASURE("getppid", 20000, MUST(syscall(SYS_getppid) >= 0));
    MEASURE("clock_gettime call", 20000, MUST(syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &ts) == 0));
    MEASURE("unknown call", 20000, MUST(syscall(999) == -1));
    MEASURE("mmap and munmap a page", 2000, MUST(munmap(mmap(0, 4096, 3, pa, -1, 0), 4096) == 0));
    MEASURE("same, touching it", 2000, char *p = mmap(0, 4096, 3, pa, -1, 0); *p = 1; MUST(p[1] == 0); MUST(munmap(p, 4096) == 0));
    double fault[ROUNDS], drop[ROUNDS];
    for (int k = 0; k < ROUNDS; k++) {
        char *p = mmap(0, PAGES * 4096, 3, pa, -1, 0);
        madvise(p, PAGES * 4096, MADV_NOHUGEPAGE);
        double t = now();
        for (long i = 0; i < PAGES; i++) p[i * 4096] = 1;
        double u = now();
        MUST(munmap(p, PAGES * 4096) == 0);
        fault[k] = (u - t) / PAGES, drop[k] = (now() - u) / PAGES;
    }
    int both = bad;
    row("page fault, 4 KiB", fault);
    bad = both;
    row("unmap a touched page", drop);
    char c = 1;
    int st;
    pipe(ping), pipe(pong);
    MEASURE("pipe, one byte in and out", 5000, MUST(write(ping[1], &c, 1) == 1); MUST(read(ping[0], &c, 1) == 1));
    MEASURE("pipe, 64 KiB in and out", 200, MUST(write(ping[1], block, 65536) == 65536); MUST(read(ping[0], block, 65536) == 65536));
    signal(SIGUSR1, count);
    MEASURE("signal to itself, handled", 5000, int before = signals; raise(SIGUSR1); MUST(signals == before + 1));
    MEASURE("thread, start and join", 200, pthread_t t; MUST(pthread_create(&t, 0, idle, 0) == 0); MUST(pthread_join(t, 0) == 0));
    pthread_t t;
    pthread_create(&t, 0, echo, 0);
    MEASURE("pipe, to a thread and back", 500, MUST(write(ping[1], &c, 1) == 1); MUST(read(pong[0], &c, 1) == 1));
    close(ping[1]), pthread_join(t, 0);
    MEASURE("fork, exit, wait", 100, int p = fork(); if (!p) _exit(0); MUST(waitpid(p, &st, 0) == p && fine(p, st)));
    MEASURE("vfork, exec, exit, wait", 50, int p = vfork(); if (!p) { execl(argv[0], argv[0], "exit", (char *)0); _exit(1); } MUST(waitpid(p, &st, 0) == p && fine(p, st)));
    // The same with memory to copy the tables of.
    char *much = mmap(0, 64 << 20, 3, pa, -1, 0);
    madvise(much, 64 << 20, MADV_NOHUGEPAGE);
    for (long i = 0; i < 64 << 20; i += 4096) much[i] = 1;
    MEASURE("fork with 64 MiB, exit, wait", 5, int p = fork(); if (!p) _exit(0); MUST(waitpid(p, &st, 0) == p && fine(p, st)));
    // Last, because a program that ran on two processors pays more for unmapping from then on, on some kernels.
    for (int k = 0; k < 5; k++) bad |= goes_back() > 0;
    MEASURE("clock_gettime of the C library", 20000, MUST(clock_gettime(CLOCK_MONOTONIC, &ts) == 0));
    fflush(stdout);
    usleep(50000);
    // As the first program on Linux this must stop the machine itself.
    if (getpid() == 1) syscall(SYS_reboot, 0xfee1dead, 0x28121969, 0x4321fedc, 0);
    return 0;
}
