// Threads: a counter under a mutex, a queue with conditions, thread-local memory, faults and forks from many threads
// at once, memory calls that other processors must notice, and a wait that times out.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <setjmp.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/select.h>
#include <sys/sendfile.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/timerfd.h>
#include <sys/uio.h>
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
// ---- threads share descriptors: each at random makes, closes, replaces, reads, writes, polls, watches, sends and forks on the
// same few. Nothing is checked but that the kernel lives, and how much was done. A hold on a file that is missing, or let go
// of twice, shows as a broken list of free objects.
#define SLOTS 24
#define LOW 10
#define KINDS 33
static atomic_long sh_did[KINDS], sh_fine[KINDS]; static atomic_int sh_over; static int sh_carry[2], sh_file_;
static uint64_t sh_draw(uint64_t *s) { *s ^= *s << 13; *s ^= *s >> 7; *s ^= *s << 17; return *s; }
static void sh_put(int fd, int slot) { if (fd >= 0) { dup2(fd, LOW + slot); close(fd); } }
static long sh_give(int fd) {
    char c = 1, room[CMSG_SPACE(sizeof(int))] = {0}; struct iovec v = {&c, 1}; struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1, .msg_control = room, .msg_controllen = sizeof room}; struct cmsghdr *h = CMSG_FIRSTHDR(&m);
    h->cmsg_level = SOL_SOCKET, h->cmsg_type = SCM_RIGHTS, h->cmsg_len = CMSG_LEN(sizeof(int)); memcpy(CMSG_DATA(h), &fd, 4); return sendmsg(sh_carry[1], &m, MSG_DONTWAIT);
}
static long sh_take(int from, int slot) {
    char c[8], room[CMSG_SPACE(sizeof(int) * 4)]; struct iovec v = {c, 8}; struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1, .msg_control = room, .msg_controllen = sizeof room}; long n = recvmsg(from, &m, MSG_DONTWAIT);
    if (n >= 0) for (struct cmsghdr *h = CMSG_FIRSTHDR(&m); h; h = CMSG_NXTHDR(&m, h)) if (h->cmsg_type == SCM_RIGHTS) { int f; memcpy(&f, CMSG_DATA(h), 4); if (slot % 3) sh_put(f, slot); else close(f); }
    return n;
}
static unsigned long sh_ops = (1ul << KINDS) - 1; // a bit for each kind of step
static long sh_step(uint64_t *s) {
    int what; do what = sh_draw(s) % KINDS; while (!(sh_ops >> what & 1)); int a = LOW + sh_draw(s) % SLOTS, b = LOW + sh_draw(s) % SLOTS, p[2]; static __thread char buffer[70000]; size_t len = sh_draw(s) % 5 ? sh_draw(s) % 200 : sh_draw(s) % sizeof buffer; long r = -1;
    sh_did[what]++;
    switch (what) {
    case 0: case 1: if ((r = pipe2(p, sh_draw(s) % 4 ? O_NONBLOCK : 0)) == 0) sh_put(p[0], a - LOW), sh_put(p[1], b - LOW); break;
    case 2: case 3: if ((r = socketpair(AF_UNIX, (sh_draw(s) % 2 ? SOCK_STREAM : SOCK_DGRAM) | (sh_draw(s) % 4 ? SOCK_NONBLOCK : 0), 0, p)) == 0) sh_put(p[0], a - LOW), sh_put(p[1], b - LOW); break;
    case 4: r = close(a); break;
    case 5: r = dup2(a, b); break;
    case 6: case 7: case 8: { struct pollfd q = {a, POLLIN, 0}; if (poll(&q, 1, sh_draw(s) % 4) >= 0) r = read(a, buffer, len); break; }
    case 9: case 10: case 11: { struct pollfd q = {a, POLLOUT, 0}; if (poll(&q, 1, sh_draw(s) % 4) >= 0 && q.revents & POLLOUT) r = write(a, buffer, len % 4096); break; }
    case 12: { struct pollfd q[SLOTS]; for (int i = 0; i < SLOTS; i++) q[i] = (struct pollfd){LOW + i, i % 2 ? POLLIN : POLLOUT, 0}; r = poll(q, SLOTS, sh_draw(s) % 3); break; }
    case 13: { fd_set in; FD_ZERO(&in); for (int i = 0; i < 6; i++) FD_SET(LOW + sh_draw(s) % SLOTS, &in); struct timeval t = {0, sh_draw(s) % 2000}; r = select(LOW + SLOTS, &in, 0, 0, &t); break; }
    case 14: sh_put(r = epoll_create1(0), a - LOW); break;
    case 15: case 16: { int ep = epoll_create1(0); struct epoll_event e[4]; for (int i = 0; i < 5; i++) { e[0].events = EPOLLIN | EPOLLOUT | (sh_draw(s) % 2 ? EPOLLET : 0); epoll_ctl(ep, 1, LOW + sh_draw(s) % SLOTS, &e[0]); } r = epoll_wait(ep, e, 4, sh_draw(s) % 3); close(ep); break; }
    case 17: { struct epoll_event e[4] = {{.events = EPOLLIN | EPOLLOUT}}; epoll_ctl(a, 1 + sh_draw(s) % 3, b, e); r = epoll_wait(a, e, 4, sh_draw(s) % 3); break; }
    case 18: r = sh_give(a); if (sh_draw(s) % 2) close(a); break;
    case 19: r = sh_take(sh_carry[0], a - LOW); if (r < 0) r = sh_take(b, a - LOW); break;
    case 20: { off_t o = 0; fcntl(b, F_SETFL, O_NONBLOCK); r = sendfile(b, sh_file_, &o, len); break; }
    case 21: r = shutdown(a, sh_draw(s) % 3); break;
    case 22: { int l = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0), c; struct sockaddr_in x = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)}; socklen_t n = sizeof x; if (l >= 0 && !bind(l, (void *)&x, n) && !listen(l, 4) && !getsockname(l, (void *)&x, &n) && (c = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0)) >= 0) { connect(c, (void *)&x, n); struct pollfd q = {l, POLLIN, 0}; poll(&q, 1, 5); r = accept4(l, 0, 0, SOCK_NONBLOCK); sh_put(r, a - LOW); sh_put(c, b - LOW); } if (l >= 0) close(l); break; }
    case 24: { int u = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0), v = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0); struct sockaddr_in x = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)}; socklen_t n = sizeof x; if (u >= 0 && v >= 0 && !bind(u, (void *)&x, n) && !getsockname(u, (void *)&x, &n) && !connect(v, (void *)&x, n)) r = send(v, buffer, 99, 0); sh_put(u, a - LOW), sh_put(v, b - LOW); break; }
    case 25: { struct itimerspec t = {{0, 3000000}, {0, 1000000}}; r = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK); timerfd_settime(r, 0, &t, 0); sh_put(r, a - LOW); break; }
    case 26: { sigset_t m; sigemptyset(&m), sigaddset(&m, SIGUSR2), sigaddset(&m, SIGCHLD); r = signalfd(-1, &m, SFD_NONBLOCK); sh_put(r, a - LOW); break; }
    case 27: { r = inotify_init1(IN_NONBLOCK); inotify_add_watch(r, "/", IN_CREATE | IN_DELETE | IN_CLOSE); char name[20]; sprintf(name, "/sh%d", a); int f = open(name, O_RDWR | O_CREAT, 0600); sh_put(f, b - LOW), sh_put(r, a - LOW); unlink(name); break; }
    case 28: { // What it reads are descriptors, so nobody else may read from one with a mark.
        int w = syscall(SYS_fanotify_init, 2, O_RDONLY); if (w >= 0 && !(r = syscall(SYS_fanotify_mark, w, 1, 0x20ul, AT_FDCWD, "/some"))) { close(open("/some", O_RDONLY)); long n = read(w, buffer, 4096); /* Another thread may have put something else there. */ for (char *e = buffer; n >= 24 && *(int *)e == 24 && e[4] == 3; n -= 24, e += 24) { int f = *(int *)(e + 16); if (f >= 0) sh_put(f, a - LOW); } } if (w >= 0) close(w); sh_put(syscall(SYS_fanotify_init, 2, O_RDONLY), b - LOW); break; }
    case 29: r = syscall(SYS_pidfd_open, getpid(), 0); sh_put(r, a - LOW); break;
    case 30: { r = memfd_create("sh", 0); if (r >= 0 && !ftruncate(r, 16384)) { char *m = mmap(0, 16384, 3, MAP_SHARED, r, 0); sh_put(r, a - LOW); if (m != MAP_FAILED) { m[5000] = 1; munmap(m, 16384); } } break; }
    case 31: { r = open("/dev/ptmx", O_RDWR | O_NONBLOCK | O_NOCTTY); int no = 0; if (r >= 0) { ioctl(r, TIOCSPTLCK, &no); sh_put(ioctl(r, TIOCGPTPEER, O_RDWR | O_NONBLOCK | O_NOCTTY), b - LOW); sh_put(r, a - LOW); } break; }
    case 32: if (sh_draw(s) % 2) sh_put(r = open("/", O_RDONLY | O_DIRECTORY), a - LOW); else r = syscall(SYS_getdents64, a, buffer, 4096); break;
    default: { if (sh_draw(s) % 8) { sh_put(r = eventfd(0, EFD_NONBLOCK), a - LOW); break; } pid_t k = fork(); if (!k) { uint64_t z = *s ^ 0x5555; for (int i = 0; i < 40; i++) { int w = LOW + sh_draw(&z) % SLOTS; struct pollfd q = {w, POLLIN, 0}; if (i % 3 == 0) close(w); else if (i % 3 == 1) { if (poll(&q, 1, 0) > 0) { fcntl(w, F_SETFL, O_NONBLOCK); (void)!read(w, buffer, 100); } } else dup2(w, LOW + sh_draw(&z) % SLOTS); } _exit(0); } if (k > 0) { waitpid(k, 0, 0); r = 0; } }
    }
    if (r >= 0) sh_fine[what]++;
    return r;
}
static void sh_none(int x) { (void)x; }
static void *sh_run(void *a) { uint64_t s = (uint64_t)(uintptr_t)a * 0x9e3779b97f4a7c15 | 1; while (!atomic_load(&sh_over)) sh_step(&s); return 0; }
// `threads share SECONDS SEED THREADS KINDS`, where the last is a bit for each kind of step, in hexadecimal.
static int sh_main(int argc, char **argv) {
    if (argc > 4) sh_ops = strtoul(argv[4], 0, 16);
    mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mkdir("/dev/pts", 0755), mount("pts", "/dev/pts", "devpts", 0, 0);
    int seconds = argc > 1 ? atoi(argv[1]) : 10, seed = argc > 2 ? atoi(argv[2]) : 1, n = argc > 3 ? atoi(argv[3]) : 24; pthread_t t[64]; struct sigaction sa = {.sa_handler = sh_none}; setvbuf(stdout, 0, _IOLBF, 0);
    signal(SIGPIPE, SIG_IGN); sigaction(SIGUSR1, &sa, 0); sh_file_ = open("/some", O_RDWR | O_CREAT, 0600); dup2(sh_file_, 5), sh_file_ = 5; for (int i = 0; i < 64; i++) (void)!write(5, "0123456789012345678901234567890123456789012345678901234567890123", 64);
    socketpair(AF_UNIX, SOCK_DGRAM, 0, sh_carry); dup2(sh_carry[0], 6), dup2(sh_carry[1], 7), sh_carry[0] = 6, sh_carry[1] = 7;
    for (long i = 0; i < n; i++) pthread_create(&t[i], 0, sh_run, (void *)(i + 1 + seed * 1000L));
    // Those that wait in a descriptor nobody can reach any more are called out by a signal.
    for (time_t end = time(0) + seconds; time(0) < end;) { usleep(20000); for (int i = 0; i < n; i++) pthread_kill(t[i], SIGUSR1); }
    atomic_store(&sh_over, 1); for (int i = 0; i < n; i++) { while (pthread_tryjoin_np(t[i], 0)) { pthread_kill(t[i], SIGUSR1); usleep(1000); } }
    long all = 0, good = 0; printf("share did"); for (int i = 0; i < KINDS; i++) all += sh_did[i], good += sh_fine[i], printf(" %d:%ld/%ld", i, atomic_load(&sh_fine[i]), atomic_load(&sh_did[i])); printf("\nshare done %ld steps, %ld worked\n", all, good); return 0;
}
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "share")) return sh_main(argc - 1, argv + 1);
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
