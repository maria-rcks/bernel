// Threads: a counter under a mutex, a queue with conditions, thread-local memory, faults and forks from many threads
// at once, memory calls that other processors must notice, and a wait that times out.
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <setjmp.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#define N 8
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t full = PTHREAD_COND_INITIALIZER, empty = PTHREAD_COND_INITIALIZER;
static long count, queue[16], in, out, sum;
static __thread long mine;
static atomic_long bad, hits;
static char *volatile page;
static void *add(void *a) { for (int i = 0; i < 50000; i++) { pthread_mutex_lock(&m); count++; pthread_mutex_unlock(&m); mine++; } if (mine != 50000) bad++; return a; }
static void *put(void *a) {
    for (long i = 1; i <= 20000; i++) {
        pthread_mutex_lock(&m);
        while (in - out == 16) pthread_cond_wait(&full, &m);
        queue[in++ % 16] = i;
        pthread_cond_signal(&empty), pthread_mutex_unlock(&m);
    }
    return 0;
}
static void *take(void *a) {
    for (long i = 1; i <= 20000; i++) {
        pthread_mutex_lock(&m);
        while (in == out) pthread_cond_wait(&empty, &m);
        sum += queue[out++ % 16];
        pthread_cond_signal(&full), pthread_mutex_unlock(&m);
    }
    return 0;
}
static void *churn(void *a) {
    long id = (long)a;
    for (int i = 0; i < 300; i++) {
        long n = 1 + (i * 7 + id) % 40;
        char *p = mmap(0, n * 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        for (long k = 0; k < n; k++) { if (p[k * 4096]) bad++; p[k * 4096] = id + 1; }
        for (long k = 0; k < n; k++) if (p[k * 4096] != id + 1) bad++;
        if (munmap(p, n * 4096)) bad++;
    }
    return 0;
}
static void *forks(void *a) {
    long id = (long)a;
    int own = id;
    for (int i = 0; i < 25; i++) {
        int st, pid = fork();
        if (!pid) { own += 1; _exit(own == id + 1 ? 5 : 6); }
        if (pid < 0 || waitpid(pid, &st, 0) != pid || !WIFEXITED(st) || WEXITSTATUS(st) != 5 || own != id) bad++;
    }
    return 0;
}
static void lost(int s) { hits++; pthread_exit(0); }
// Reads a page until another thread takes it away; it must notice, on whatever processor it runs.
static void *watch(void *a) { while (*page == 1) ; return 0; }
static void all(void *(*f)(void *), int n) {
    pthread_t t[2 * N];
    for (long i = 0; i < n; i++) if (pthread_create(t + i, 0, f, (void *)i)) bad++;
    for (int i = 0; i < n; i++) pthread_join(t[i], 0);
}
// On fewer processors than threads, each gives way after a while, or a round would take two turns.
// One side has only a compiler's fence, and the other has the kernel put a real one into it. Never may both miss the other.
static volatile int f_mine, f_its, f_ready, f_done, round_, f_one, f_two;
static void *f_light(void *a) { int seen = 0; for (;;) { for (int w = 0; round_ == seen; w++) { if (f_done) return 0; if (w > 100000) sched_yield(); } seen = round_; f_mine = 1; __asm__ volatile("" ::: "memory"); f_one = f_its; __atomic_store_n(&f_ready, seen, __ATOMIC_RELEASE); } }
static void fences(void) {
    #define FENCE(what) syscall(SYS_membarrier, what, 0, 0)
    errno = 0; long early = FENCE(8); printf("asked too early: %ld %d\n", early, errno == EPERM), printf("there are %d\n", (FENCE(0) & 0x7f) == 0x7f), printf("strange ones %ld %ld\n", FENCE(1 << 20), syscall(SYS_membarrier, 0, 5, 0)), printf("say so %ld %ld %ld\n", FENCE(16), FENCE(64), FENCE(4));
    pthread_t l; pthread_create(&l, 0, f_light, 0); int kinds[] = {8, 32, 2}; long both = 0, failed = 0;
    for (int i = 1; i <= 6000; i++) { f_mine = f_its = 0, __atomic_store_n(&round_, i, __ATOMIC_SEQ_CST); for (volatile int w = 0; w < i % 50; w++); f_its = 1; failed += FENCE(kinds[i % 3]) != 0; f_two = f_mine; for (int w = 0; __atomic_load_n(&f_ready, __ATOMIC_ACQUIRE) != i; w++) if (w > 100000) sched_yield(); both += !f_one && !f_two; }
    f_done = 1, pthread_join(l, 0), printf("both missed it %ld, failed %ld, all of them %ld\n", both, failed, FENCE(1));
}
// One page changes hands all the time, and nobody may see an older one than was announced: neither when a processor is asked
// to forget, nor when the host has paused it, for which this wants more processors than the host has. Many short sleeps
// beside it have interrupts come everywhere.
static volatile long *volatile h_page; static long h_told, h_old; static volatile int h_over; static __thread sigjmp_buf h_back; static __thread volatile int h_tries;
static void h_hit(int s) { if (h_tries) siglongjmp(h_back, 1); _exit(99); }
static void *h_reads(void *a) { while (!h_over) { long told = __atomic_load_n(&h_told, __ATOMIC_ACQUIRE), v; if (!sigsetjmp(h_back, 1)) { h_tries = 1, v = *h_page, h_tries = 0; if (v < told) __atomic_add_fetch(&h_old, 1, __ATOMIC_RELAXED); } h_tries = 0; } return 0; }
static void *h_sleeps(void *a) { struct timespec t = {0, 30000}; while (!h_over) nanosleep(&t, 0); return 0; }
static void hands(void) {
    int rw = PROT_READ | PROT_WRITE, pa = MAP_PRIVATE | MAP_ANONYMOUS; pthread_t t[8]; long *at = mmap(0, 4096, rw, pa, -1, 0), turns = 0; *at = h_told = 1, h_page = at; signal(SIGSEGV, h_hit); for (int i = 0; i < 8; i++) pthread_create(t + i, 0, i < 4 ? h_reads : h_sleeps, 0);
    struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); do { long n = ++turns + 1, *q = mmap(0, 4096, rw, pa, -1, 0); *q = n; if (mprotect(at, 4096, PROT_READ) || mremap(q, 4096, 4096, MREMAP_MAYMOVE | MREMAP_FIXED, at) != at) bad++; __atomic_store_n(&h_told, n, __ATOMIC_RELEASE); clock_gettime(CLOCK_MONOTONIC, &b); } while ((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000 < 1500);
    h_over = 1; for (int i = 0; i < 8; i++) pthread_join(t[i], 0); signal(SIGSEGV, SIG_DFL); printf("a page that changes hands: often %d, an old one seen %ld, bad %ld\n", turns > 100, h_old, (long)bad);
}
int main(void) {
    setvbuf(stdout, 0, _IONBF, 0);
    all(add, N), printf("counter %ld, bad %ld\n", count, (long)bad);
    pthread_t t[4];
    for (int i = 0; i < 2; i++) pthread_create(t + i, 0, put, 0), pthread_create(t + 2 + i, 0, take, 0);
    for (int i = 0; i < 4; i++) pthread_join(t[i], 0);
    printf("queue %ld\n", sum);
    all(churn, N), printf("memory, bad %ld\n", (long)bad);
    all(forks, N), printf("forks, bad %ld\n", (long)bad);
    signal(SIGSEGV, lost);
    page = mmap(0, 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), *page = 1;
    pthread_t w[4];
    for (int i = 0; i < 4; i++) pthread_create(w + i, 0, watch, 0);
    usleep(20000);
    // Replaced and not only unmapped, or the C library may load a library into the gap.
    mmap(page, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    for (int i = 0; i < 4; i++) pthread_join(w[i], 0);
    printf("all noticed: %ld\n", (long)hits);
    signal(SIGSEGV, SIG_DFL);
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts), ts.tv_nsec += 20000000;
    if (ts.tv_nsec >= 1000000000) ts.tv_sec++, ts.tv_nsec -= 1000000000;
    pthread_mutex_lock(&m);
    printf("timed wait: %s\n", strerror(pthread_cond_timedwait(&full, &m, &ts)));
    fences();
    hands();
    int st, pid = fork();
    if (!pid) { pthread_create(t, 0, watch, (page = malloc(1), *page = 1, (void *)0)); usleep(5000); exit(9); }
    waitpid(pid, &st, 0), printf("exit with a busy thread: %d\n", WEXITSTATUS(st));
    tcdrain(1);
    return 0;
}
