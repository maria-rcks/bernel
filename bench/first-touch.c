// One sample per fresh boot. Compare the first pass over an anonymous buffer
// with a resident pass, then repeat after returning the dirty pages.
// musl-gcc -O2 -static bench/first-touch.c -o out/touch
// (cd out && echo touch | cpio -o -H newc > touch.cpio)
// ACCEL=kvm CPUS=1 MEM=96M ARCHIVE=out/touch.cpio tools/run.sh settle init=/touch
// Repeat with QEMU_MORE=-mem-prealloc to back guest RAM before boot.
// Separately, append -- populate to bring in the pages with one guest call.
// Compare populate_ns + first_ns with ordinary first_ns. Checks are untimed.
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/sysinfo.h>
#include <time.h>
#include <unistd.h>

#ifndef MADV_POPULATE_WRITE
#define MADV_POPULATE_WRITE 23
#endif

#define CHECK(x) do { if (!(x)) { printf("failed at line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { PAGES = 8192, WORDS = 512 };
typedef uint64_t page[WORDS];

static uint64_t now(void) {
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC, &t));
    return t.tv_sec * 1000000000ULL + t.tv_nsec;
}

static unsigned long free_kib(void) {
    struct sysinfo s;
    CHECK(!sysinfo(&s) && !s.totalswap);
    return s.freeram * s.mem_unit / 1024;
}

static void residency(page *p, int want) {
    static unsigned char in[PAGES];
    CHECK(!mincore(p, sizeof(page) * PAGES, in));
    for (int i = 0; i < PAGES; i++) CHECK((in[i] & 1) == want);
}

// Do the same read and write on both passes. Keep the rest of the checks,
// including the full scan for stale bytes, out of the timed interval.
static uint64_t touch(volatile page *p, uint64_t old, uint64_t next) {
    uint64_t wrong = 0;
    uint64_t start = now();
    for (int i = 0; i < PAGES; i++) {
        wrong |= p[i][0] ^ (old ? old + i : 0);
        p[i][0] = next + i;
    }
    uint64_t elapsed = now() - start;
    CHECK(!wrong && elapsed);
    return elapsed;
}

int main(int argc, char **argv) {
    CHECK(argc == 1 || (argc == 2 && !strcmp(argv[1], "populate")));
    CHECK(sysconf(_SC_PAGESIZE) == (long)sizeof(page));
    size_t len = PAGES * sizeof(page);
    uint64_t populate[2] = {0}, first[2], resident[2];
    unsigned long before[2], full[2], after[2];
    page *p = NULL;
    for (int run = 0; run < 2; run++) {
        int flags = MAP_PRIVATE | MAP_ANONYMOUS;
        page *q = mmap(p, len, PROT_READ | PROT_WRITE, flags | (run ? MAP_FIXED_NOREPLACE : 0), -1, 0);
        CHECK(q != MAP_FAILED && (!run || q == p));
        p = q;
        residency(p, 0);
        before[run] = free_kib();
        if (argc == 2) {
            uint64_t start = now();
            CHECK(!madvise(p, len, MADV_POPULATE_WRITE));
            populate[run] = now() - start;
            CHECK(populate[run]);
            residency(p, 1);
        }
        first[run] = touch(p, 0, 1);
        resident[run] = touch(p, 1, PAGES + 1);
        full[run] = free_kib();
        residency(p, 1);
        for (int i = 0; i < PAGES; i++) {
            CHECK(p[i][0] == (uint64_t)PAGES + 1 + i);
            for (int j = 1; j < WORDS; j++) CHECK(!p[i][j]);
        }
        if (!run) memset(p, 0xa5, len);
        CHECK(!munmap(p, len));
        after[run] = free_kib();
    }
    for (int i = 0; i < 2; i++)
        printf("%s pages %d populate_ns %lu first_ns %lu resident_ns %lu free_before_kib %lu free_full_kib %lu free_after_kib %lu\n",
               i ? "remap" : "initial", PAGES, populate[i], first[i], resident[i], before[i], full[i], after[i]);
    return 0;
}
