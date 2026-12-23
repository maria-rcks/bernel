// Threads of one program that map, touch and unmap a page all the time, and other mixes. argv[1] = threads.
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
static int N, stop; static long done[64][8];
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void one(long i) { while (!__atomic_load_n(&stop, __ATOMIC_RELAXED)) { char *p = mmap(0, 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); *p = 1; munmap(p, 4096); done[i][0]++; } }
static void untouched(long i) { while (!__atomic_load_n(&stop, __ATOMIC_RELAXED)) { char *p = mmap(0, 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); munmap(p, 4096); done[i][0]++; } }
static void many(long i) { while (!__atomic_load_n(&stop, __ATOMIC_RELAXED)) { char *p = mmap(0, 1 << 18, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); for (int k = 0; k < 64; k++) p[k * 4096] = 1; munmap(p, 1 << 18); done[i][0]++; } }
static void protect(long i) { char *p = mmap(0, 8192, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); while (!__atomic_load_n(&stop, __ATOMIC_RELAXED)) { *p = 1; mprotect(p, 4096, 1); mprotect(p, 4096, 3); done[i][0]++; } }
static void faults(long i) { while (!__atomic_load_n(&stop, __ATOMIC_RELAXED)) { char *p = mmap(0, 1 << 24, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); madvise(p, 1 << 24, MADV_NOHUGEPAGE); for (int k = 0; k < 4096; k++) p[k * 4096L] = 1; munmap(p, 1 << 24); done[i][0] += 4096; } }
static void (*job)(long);
static void *thread(void *a) { job((long)a); return 0; }
static void run(const char *name, void (*f)(long)) { pthread_t t[64]; job = f, stop = 0; for (long i = 0; i < N; i++) done[i][0] = 0; double a = now(); for (long i = 0; i < N; i++) pthread_create(&t[i], 0, thread, (void *)i); usleep(400000); stop = 1; double b = now(); long all = 0; for (long i = 0; i < N; i++) pthread_join(t[i], 0), all += done[i][0]; printf("churn %-22s n=%d %10.0f\n", name, N, all / (b - a) / 1000); fflush(stdout); }
int main(int argc, char **argv) { for (int k = 1; k < argc; k++) { N = atoi(argv[k]); run("map touch unmap", one), run("map unmap", untouched), run("64 pages at a time", many), run("mprotect twice", protect), run("page faults", faults); } return 0; }
