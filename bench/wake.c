// Run with one processor. Two busy threads keep one waiting when the timer goes off.
// As in bos's desktop probe, wake 120 times a second and do about 2 ms of work each time.
// musl-gcc -O2 -static -pthread bench/wake.c -o out/wake
// (cd out && echo wake | cpio -o -H newc > wake.cpio)
// CPUS=1 ARCHIVE=out/wake.cpio tools/run.sh init=/wake
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static atomic_int stop;
static unsigned long turns[2];

static void *busy(void *out) {
    unsigned long n = 0;
    while (!atomic_load_explicit(&stop, memory_order_relaxed)) n++;
    *(unsigned long *)out = n;
    return NULL;
}

static int64_t now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) { perror("clock_gettime"); exit(1); }
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static int cmp(const void *a, const void *b) {
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

int main(void) {
    enum { frames = 960, period = 8333333 };
    int64_t wake[frames], done[frames], start = now();
    volatile double value = 1;
    long count = 0;
    while (now() - start < 400000000) {
        for (int j = 0; j < 1000; j++) value = value * 1.0000001 + 1e-9;
        count += 1000;
    }
    count /= 200;
    if (!count) return 1;
    pthread_t workers[2];
    for (int i = 0; i < 2; i++) if (pthread_create(&workers[i], NULL, busy, &turns[i])) return 1;
    int missed = 0;
    int64_t at = now() + period;
    for (int i = 0; i < frames; i++) {
        struct timespec until = { at / 1000000000, at % 1000000000 };
        int r;
        do { r = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL); } while (r == EINTR);
        if (r) return 1;
        wake[i] = now() - at;
        if (wake[i] < 0) return 1;
        for (long j = 0; j < count; j++) value = value * 1.0000001 + 1e-9;
        done[i] = now() - at;
        if (done[i] > period) missed++;
        at += period;
        if (now() > at) at = now() + period;
    }
    atomic_store(&stop, 1);
    for (int i = 0; i < 2; i++) if (pthread_join(workers[i], NULL) || !turns[i]) return 1;
    qsort(wake, frames, sizeof *wake, cmp);
    qsort(done, frames, sizeof *done, cmp);
    printf("wake p50 %ld us, p99 %ld us, done p99 %ld us, missed %d/%d, worker loops %lu %lu\n",
           (long)(wake[frames/2]/1000), (long)(wake[frames*99/100]/1000),
           (long)(done[frames*99/100]/1000), missed, frames, turns[0], turns[1]);
    return 0;
}
