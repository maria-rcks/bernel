// What the kernel costs a program. Each line is the best and the middle of many rounds, in nanoseconds.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
static double now(void) { struct timespec t; syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }
static int order(const void *a, const void *b) { double x = *(double *)a, y = *(double *)b; return (x > y) - (x < y); }
#define ROUNDS 41
#define MEASURE(name, count, body) do { double r[ROUNDS]; \
    for (int k = 0; k < ROUNDS; k++) { double t = now(); for (long i = 0; i < (count); i++) { body; } r[k] = (now() - t) / (count); } \
    qsort(r, ROUNDS, sizeof *r, order); printf("bench %-28s %9.1f %9.1f\n", name, r[0], r[ROUNDS / 2]); } while (0)
#define PAGES 2048
int main(void) {
    int pa = MAP_PRIVATE | MAP_ANONYMOUS;
    struct timespec ts;
    MEASURE("getppid", 20000, syscall(SYS_getppid));
    MEASURE("clock_gettime call", 20000, syscall(SYS_clock_gettime, CLOCK_MONOTONIC, &ts));
    MEASURE("unknown call", 20000, syscall(999));
    MEASURE("mmap and munmap a page", 2000, munmap(mmap(0, 4096, 3, pa, -1, 0), 4096));
    MEASURE("same, touching it", 2000, char *p = mmap(0, 4096, 3, pa, -1, 0); *p = 1; munmap(p, 4096));
    double fault[ROUNDS], drop[ROUNDS];
    for (int k = 0; k < ROUNDS; k++) {
        char *p = mmap(0, PAGES * 4096, 3, pa, -1, 0);
        madvise(p, PAGES * 4096, MADV_NOHUGEPAGE);
        double t = now();
        for (long i = 0; i < PAGES; i++) p[i * 4096] = 1;
        double u = now();
        munmap(p, PAGES * 4096);
        fault[k] = (u - t) / PAGES, drop[k] = (now() - u) / PAGES;
    }
    qsort(fault, ROUNDS, sizeof *fault, order), qsort(drop, ROUNDS, sizeof *drop, order);
    printf("bench %-28s %9.1f %9.1f\n", "page fault, 4 KiB", fault[0], fault[ROUNDS / 2]);
    printf("bench %-28s %9.1f %9.1f\n", "unmap a touched page", drop[0], drop[ROUNDS / 2]);
    fflush(stdout);
    // As the first program on Linux this must stop the machine itself.
    if (getpid() == 1) syscall(SYS_reboot, 0xfee1dead, 0x28121969, 0x4321fedc, 0);
    return 0;
}
