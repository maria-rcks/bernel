// Threads: a counter under a mutex, a queue with conditions, thread-local memory, faults and forks from many threads
// at once, memory calls that other processors must notice, and a wait that times out.
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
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
    int st, pid = fork();
    if (!pid) { pthread_create(t, 0, watch, (page = malloc(1), *page = 1, (void *)0)); usleep(5000); exit(9); }
    waitpid(pid, &st, 0), printf("exit with a busy thread: %d\n", WEXITSTATUS(st));
    tcdrain(1);
    return 0;
}
