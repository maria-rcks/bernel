// Corners of calls that a reader of the kernel found wrong, each once. Prints the same on bernel and Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <linux/futex.h>
#include <linux/inet_diag.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <linux/sock_diag.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <pthread.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { if (r < 0) printf("%-58s %s\n", what, strerror(errno)); else printf("%-58s %ld\n", what, r); }

static void names(void) {
    char p[200], b[200]; mkdir("/e", 0755), mkdir("/e/d", 0755);
    for (int i = 0; i < 3; i++) sprintf(p, "/e/d/%d%099d", i, 0), close(open(p, O_CREAT | O_WRONLY, 0644));
    int d = open("/e/d", O_RDONLY);
    say("names, with room for none", syscall(SYS_getdents64, d, b, 10)), say("room for the dots", syscall(SYS_getdents64, d, b, 64)), say("no room for the next", syscall(SYS_getdents64, d, b, 64));
    long n = 0, r; while ((r = syscall(SYS_getdents64, d, b, 130)) > 0) n++;
    printf("one by one: %ld, then %ld\n", n, r), say("room for none at the end", syscall(SYS_getdents64, d, b, 0)), close(d);
}
static void nameless(void) {
    int f = open("/e/f", O_CREAT | O_RDWR, 0640), z = open("/dev/zero", O_RDONLY), p[2]; pipe(p);
    say("link of an open file", linkat(f, "", AT_FDCWD, "/e/g", AT_EMPTY_PATH)), say("link of a pipe", linkat(p[0], "", AT_FDCWD, "/e/h", AT_EMPTY_PATH)), say("without the flag", linkat(f, "", AT_FDCWD, "/e/h", 0));
    struct stat a, b; fstat(f, &a), stat("/e/g", &b), printf("the same file: %d, names %ld\n", a.st_ino == b.st_ino, (long)b.st_nlink);
    say("access of an open file", syscall(SYS_faccessat2, f, "", R_OK, AT_EMPTY_PATH)), say("of a pipe", syscall(SYS_faccessat2, p[0], "", R_OK, AT_EMPTY_PATH)), say("with a flag that isn't one", syscall(SYS_faccessat2, f, "", R_OK, 0x40));
    if (!fork()) { setgid(1000), setuid(1000), say("by somebody else", syscall(SYS_faccessat2, f, "", R_OK, AT_EMPTY_PATH)), exit(0); } wait(0);
    fstat(z, &a), fstatat(z, "", &b, AT_EMPTY_PATH), printf("a device asked both ways: %u:%u %u:%u, same number %d\n", major(a.st_rdev), minor(a.st_rdev), major(b.st_rdev), minor(b.st_rdev), a.st_ino == b.st_ino);
}
// ---- signals, and starting programs
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static siginfo_t last; static volatile int came;
static void heard(int s, siginfo_t *i, void *u) { last = *i, came++; }
static void hears(int sig, int flags) { struct sigaction a = {.sa_sigaction = heard, .sa_flags = SA_SIGINFO | flags}; sigaction(sig, &a, 0); }
static void waits(int n) { for (int i = 0; i < 1000 && came < n; i++) usleep(1000); }
static char state_of(int pid) { char p[40], b[200]; sprintf(p, "/proc/%d/stat", pid); int f = open(p, O_RDONLY); if (f < 0) return '-'; int n = read(f, b, 199); close(f); b[n > 0 ? n : 0] = 0; char *c = strrchr(b, ')'); return c ? c[2] : '-'; }
static void descriptions(void) {
    int st, p; hears(SIGUSR1, 0), came = 0;
    if (!(p = fork())) { setgid(1000), setuid(1000), kill(getpid(), SIGUSR1), waits(1), printf("signal of user 1000: code %d, user %d, from itself %d\n", last.si_code, last.si_uid, last.si_pid == getpid()), exit(0); } wait(0);
    sigset_t s; sigemptyset(&s), sigaddset(&s, SIGCHLD), sigprocmask(SIG_BLOCK, &s, 0);
    int a = fork(); if (!a) _exit(3); usleep(30000); int b = fork(); if (!b) { setuid(7); _exit(4); } usleep(30000);
    siginfo_t i; sigwaitinfo(&s, &i), printf("two children ended: told of the %s, status %d\n", i.si_pid == a ? "first" : "second", i.si_status); while (wait(0) > 0);
    int f = signalfd(-1, &s, 0); struct signalfd_siginfo g; if (!fork()) { setuid(7); _exit(4); } read(f, &g, sizeof g), printf("read from a descriptor: user %d, status %d\n", g.ssi_uid, g.ssi_status), wait(0), close(f);
    sigprocmask(SIG_UNBLOCK, &s, 0), hears(SIGCHLD, 0), came = 0; if (!(p = fork())) for (;;) pause();
    usleep(10000), kill(p, SIGSTOP), waits(1), printf("stopped: %d, code %d status %d\n", came, last.si_code, last.si_status), kill(p, SIGCONT), waits(2), printf("goes on: %d, code %d status %d\n", came, last.si_code, last.si_status);
    signal(SIGCHLD, SIG_DFL), kill(p, 9), waitpid(p, &st, 0);
}
static void quiet(int s) {}
static void times(void) {
    struct sigaction a = {.sa_handler = quiet, .sa_flags = SA_RESTART}; sigaction(SIGALRM, &a, 0); struct itimerval e = {{0, 100000}, {0, 100000}}, off = {0}; int word = 0; struct timespec half = {0, 500000000}; double t = now(); setitimer(ITIMER_REAL, &e, 0);
    long r = syscall(SYS_futex, &word, FUTEX_WAIT, 0, &half, 0, 0); int err = errno; setitimer(ITIMER_REAL, &off, 0); printf("a wait with a time and a handler: %s, soon %d\n", r ? strerror(err) : "fine", now() - t < 0.45);
}
static void *sleep_on_word(void *word) {
    struct timespec limit = {5, 0};
    return syscall(SYS_futex, word, FUTEX_WAIT, 0, &limit, 0, 0) == 0 ? NULL : word;
}
// Only count sleepers that the kernel has actually moved onto the queue under test.
static void queue_sleepers(int *start, int *from, int count) {
    int ready = 0;
    for (int i = 0; i < 1000 && ready < count; i++) {
        long n = syscall(SYS_futex, start, FUTEX_CMP_REQUEUE, 0, count, from, 0);
        if (n < 0 || n > count - ready) exit(1);
        ready += n;
        if (ready < count) usleep(1000);
    }
    if (ready != count) exit(1);
}
enum { N = 4 };
static void join_sleepers(pthread_t *t) {
    for (int i = 0; i < N; i++) {
        void *result;
        if (pthread_join(t[i], &result) || result) exit(1);
    }
}
static void requeue(int op, int wake, int move, int compare) {
    int start = 0, from = 0, to = 0;
    pthread_t t[N];
    for (int i = 0; i < N; i++) if (pthread_create(&t[i], NULL, sleep_on_word, &start)) exit(1);
    queue_sleepers(&start, &from, N);
    long r = syscall(SYS_futex, &from, op, wake, move, &to, compare);
    int error = errno;
    long left = syscall(SYS_futex, &from, FUTEX_WAKE, N, 0, 0, 0);
    long moved = syscall(SYS_futex, &to, FUTEX_WAKE, N, 0, 0, 0);
    join_sleepers(t);
    printf("%s wake %d move %d: %ld, then woke %ld here and %ld there\n",
           op == FUTEX_REQUEUE ? "requeue" : compare ? "compare mismatch" : "compare requeue",
           wake, move, r < 0 ? -error : r, left, moved);
}
static void requeues(void) {
    requeue(FUTEX_REQUEUE, 1, 2, 0);
    requeue(FUTEX_CMP_REQUEUE, 1, 2, 0);
    requeue(FUTEX_REQUEUE, 0, 5, 0);
    requeue(FUTEX_CMP_REQUEUE, 0, 5, 0);
    requeue(FUTEX_CMP_REQUEUE, 1, 2, 1);
    requeue(FUTEX_REQUEUE, -1, 2, 0);
    requeue(FUTEX_REQUEUE, 1, -1, 0);
    requeue(FUTEX_CMP_REQUEUE, -1, 2, 0);
    requeue(FUTEX_CMP_REQUEUE, 1, -1, 0);
    // Invalid counts take precedence even when the comparison would fail.
    requeue(FUTEX_CMP_REQUEUE, INT_MIN, 2, 1);
    requeue(FUTEX_CMP_REQUEUE, 1, INT_MIN, 1);
}
struct bit_waiter { int word, bit, expect_timeout; };
static void *sleep_on_bit(void *arg) {
    struct bit_waiter *w = arg;
    struct timespec limit;
    if (clock_gettime(CLOCK_MONOTONIC, &limit)) return arg;
    limit.tv_sec += w->expect_timeout ? 1 : 5;
    long r = syscall(SYS_futex, &w->word, FUTEX_WAIT_BITSET, 0, &limit, 0, w->bit);
    if (w->expect_timeout) return r == -1 && errno == ETIMEDOUT ? NULL : arg;
    return r == 0 ? NULL : arg;
}
static void wake_count(int op, int count, int mask) {
    struct bit_waiter w[N] = {0};
    pthread_t t[N];
    int word = 0, left = 0;
    // Queue in bit order, then probe each bit separately to see who was skipped.
    for (int i = 0; i < N; i++) {
        w[i].bit = 1 << i;
        if (pthread_create(&t[i], NULL, sleep_on_bit, &w[i])) exit(1);
        queue_sleepers(&w[i].word, &word, 1);
    }
    long r = syscall(SYS_futex, &word, op, count, 0, 0, mask);
    int error = errno;
    for (int i = 0; i < N; i++) {
        long n = syscall(SYS_futex, &word, FUTEX_WAKE_BITSET, N, 0, 0, w[i].bit);
        if (n < 0 || n > 1) exit(1);
        if (n) left |= w[i].bit;
    }
    join_sleepers(t);
    printf("%s count %d mask %x: %ld, remaining bits %x\n",
           op == FUTEX_WAKE ? "wake" : "wake bitset", count, mask, r < 0 ? -error : r, left);
}
static void wakes(void) {
    wake_count(FUTEX_WAKE, 0, 0);
    wake_count(FUTEX_WAKE, -1, 0);
    wake_count(FUTEX_WAKE, 2, 0);
    wake_count(FUTEX_WAKE_BITSET, 0, 10);
    wake_count(FUTEX_WAKE_BITSET, -1, 10);
    wake_count(FUTEX_WAKE_BITSET, 2, 10);
    wake_count(FUTEX_WAKE_BITSET, 0, 16);
    wake_count(FUTEX_WAKE_BITSET, -1, 0);

    // Start with bits 1, 2, 4 on the source and 8 on the destination.
    int from = 0, to = 0;
    for (int mismatch = 1; mismatch >= 0; mismatch--) {
        int here = 0, there = 0;
        struct bit_waiter w[N] = {0};
        pthread_t t[N];
        w[0].expect_timeout = !mismatch;
        for (int i = 0; i < N; i++) {
            w[i].bit = 1 << i;
            if (pthread_create(t + i, NULL, sleep_on_bit, w + i)) exit(1);
            queue_sleepers(&w[i].word, i < 3 ? &from : &to, 1);
        }
        long r = syscall(SYS_futex, &from, FUTEX_CMP_REQUEUE, 0, 2, &to, mismatch);
        int error = errno;
        // After a move, wake bit 2 past bits 8 and 1. Leave bit 1 to expire on its new queue.
        for (int i = 0; i < N; i++) {
            int bit = w[i].bit;
            long a = syscall(SYS_futex, &from, FUTEX_WAKE_BITSET, N, 0, 0, bit);
            long b = w[i].expect_timeout ? 0 : syscall(SYS_futex, &to, FUTEX_WAKE_BITSET, N, 0, 0, bit);
            if (a < 0 || a > 1 || b < 0 || b > 1) exit(1);
            if (a) here |= bit;
            if (b) there |= bit;
        }
        join_sleepers(t);
        long left = syscall(SYS_futex, &from, FUTEX_WAKE, N, 0, 0, 0);
        long moved = syscall(SYS_futex, &to, FUTEX_WAKE, N, 0, 0, 0);
        printf("bitset requeue %s: %ld, woke bits %x here and %x there, left %ld and %ld\n",
               mismatch ? "mismatch" : "with timeout", r < 0 ? -error : r, here, there, left, moved);
    }

    // Reuse the queues after timeout. Remove the tail (bit 2), append bits 4 and 8
    // after bit 1, then move all three back to the emptied source.
    struct bit_waiter w[N] = {0};
    pthread_t t[N];
    long tail = 0;
    for (int i = 0; i < N; i++) {
        w[i].bit = 1 << i;
        if (pthread_create(t + i, NULL, sleep_on_bit, w + i)) exit(1);
        queue_sleepers(&w[i].word, i < 2 ? &to : &from, 1);
        if (i == 1) tail = syscall(SYS_futex, &to, FUTEX_WAKE_BITSET, 1, 0, 0, w[i].bit);
    }
    long moved = syscall(SYS_futex, &from, FUTEX_CMP_REQUEUE, 0, N, &to, 0);
    long back = syscall(SYS_futex, &to, FUTEX_REQUEUE, 0, N, &from, 0);
    // Probe immediately after each ordinary wake to check exactly which waiter left.
    for (int bit = 1; bit <= 8; bit <<= 1) {
        if (bit == 2) continue;
        if (syscall(SYS_futex, &from, FUTEX_WAKE, 1, 0, 0, 0) != 1 ||
            syscall(SYS_futex, &from, FUTEX_WAKE_BITSET, 1, 0, 0, bit)) exit(1);
    }
    join_sleepers(t);
    printf("requeue fifo: woke tail %ld, moved %ld, moved back %ld\n", tail, moved, back);
}
static void futex_flags(void) {
    int start = 0, word = 0, to = 0;
    const int rt = FUTEX_CLOCK_REALTIME, unknown = 0x200;
    struct timespec bad = {0, 1000000000}, now;
    // The word differs so even a wait that ignores the flag cannot block.
    say("wait with realtime", syscall(SYS_futex, &word, FUTEX_WAIT | rt, 1, 0, 0, 0));
    say("private wait with realtime and a bad time", syscall(SYS_futex, &word, FUTEX_WAIT_PRIVATE | rt, 1, &bad, 0, 0));
    say("wait with an unknown flag and a bad time", syscall(SYS_futex, &word, FUTEX_WAIT | unknown, 1, &bad, 0, 0));
    say("bitset wait with an unknown flag", syscall(SYS_futex, &word, FUTEX_WAIT_BITSET | unknown, 1, 0, 0, 1));
    if (clock_gettime(CLOCK_MONOTONIC, &now)) exit(1);
    say("bitset wait at monotonic deadline", syscall(SYS_futex, &word, FUTEX_WAIT_BITSET, 0, &now, 0, 1));
    if (clock_gettime(CLOCK_REALTIME, &now)) exit(1);
    say("private bitset wait at realtime deadline", syscall(SYS_futex, &word, FUTEX_WAIT_BITSET_PRIVATE | rt, 0, &now, 0, 1));

    pthread_t t[N];
    for (int i = 0; i < N; i++) if (pthread_create(&t[i], NULL, sleep_on_word, &start)) exit(1);
    queue_sleepers(&start, &word, N);
    say("wake with realtime", syscall(SYS_futex, &word, FUTEX_WAKE | rt, 1, 0, 0, 0));
    say("bitset wake with realtime", syscall(SYS_futex, &word, FUTEX_WAKE_BITSET | rt, 1, 0, 0, 1));
    say("requeue with realtime", syscall(SYS_futex, &word, FUTEX_REQUEUE | rt, 0, 1, &to, 0));
    say("compare requeue with realtime", syscall(SYS_futex, &word, FUTEX_CMP_REQUEUE | rt, 0, 1, &to, 0));
    say("wake with an unknown high bit", syscall(SYS_futex, &word, FUTEX_WAKE | INT_MIN, 1, 0, 0, 0));
    say("requeue with an unknown flag", syscall(SYS_futex, &word, FUTEX_REQUEUE | unknown, 0, 1, &to, 0));
    long left = syscall(SYS_futex, &word, FUTEX_WAKE, N, 0, 0, 0);
    long moved = syscall(SYS_futex, &to, FUTEX_WAKE, N, 0, 0, 0);
    join_sleepers(t);
    printf("after invalid flags: woke %ld here and %ld there\n", left, moved);
}
// Start two sleepers on each word. The comparison uses the value before the update.
static void wake_op(const char *name, int initial, unsigned op, int same, int count) {
    int words[2] = {0}, *a = words, *b = words + !same;
    *b = initial;
    pthread_t t[N];
    struct bit_waiter w[N] = {0};
    for (int i = 0; i < N; i++) {
        w[i].bit = 1 << i;
        if (pthread_create(t + i, NULL, sleep_on_bit, w + i)) exit(1);
        queue_sleepers(&w[i].word, i < 2 ? a : b, 1);
    }
    long r = syscall(SYS_futex, a, FUTEX_WAKE_OP, count, 2, b, op);
    int error = errno;
    // On success the oldest on a must be gone. With one queue the second wake continues in order.
    if (r > 0 && syscall(SYS_futex, a, FUTEX_WAKE_BITSET, N, 0, 0, same ? 7 : 1)) exit(1);
    long left = syscall(SYS_futex, a, FUTEX_WAKE, N, 0, 0, 0);
    long other = syscall(SYS_futex, b, FUTEX_WAKE, N, 0, 0, 0);
    join_sleepers(t);
    printf("wake op %s: %ld, word %d, left %ld and %ld\n", name, r < 0 ? -error : r, *b, left, other);
}
static void wake_ops(void) {
    wake_op("set", 7, FUTEX_OP(FUTEX_OP_SET, 0, FUTEX_OP_CMP_EQ, 7), 0, 1);
    wake_op("false", 7, FUTEX_OP(FUTEX_OP_SET, 0, FUTEX_OP_CMP_EQ, 0), 0, 1);
    wake_op("same", -2, FUTEX_OP(FUTEX_OP_ADD, -3, FUTEX_OP_CMP_LT, -1), 1, 1);
    wake_op("shift", 2, FUTEX_OP((FUTEX_OP_OR | (unsigned)FUTEX_OP_OPARG_SHIFT), 31, FUTEX_OP_CMP_GE, 2), 0, 0);
    wake_op("and not", 7, FUTEX_OP(FUTEX_OP_ANDN, 3, FUTEX_OP_CMP_GT, -1), 0, -1);
    wake_op("xor", -3, FUTEX_OP(FUTEX_OP_XOR, -1, FUTEX_OP_CMP_LE, -3), 0, 1);
    wake_op("wrap", INT_MAX, FUTEX_OP(FUTEX_OP_ADD, 1, FUTEX_OP_CMP_NE, -1), 0, 1);
    wake_op("bad op", 7, FUTEX_OP(5, 2, 0, 7), 0, 1);
    wake_op("bad comparison", 7, FUTEX_OP(FUTEX_OP_SET, 2, 6, 7), 0, 1);
    int a = 0, *b = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    if (b == MAP_FAILED) exit(1);
    unsigned op = FUTEX_OP(FUTEX_OP_ADD, 5, FUTEX_OP_CMP_EQ, 0);
    say("wake op private first write", syscall(SYS_futex, &a, FUTEX_WAKE_OP_PRIVATE, 1, 1, b, op));
    say("wake op unaligned", syscall(SYS_futex, &a, FUTEX_WAKE_OP, 1, 1, (char *)b + 1, op));
    if (mprotect(b, 4096, PROT_READ)) exit(1);
    say("wake op read only", syscall(SYS_futex, &a, FUTEX_WAKE_OP, 1, 1, b, op));
    printf("wake op final word %d\n", *b);
    if (mprotect(b, 4096, PROT_NONE)) exit(1);
    say("wake op inaccessible first", syscall(SYS_futex, b, FUTEX_WAKE_OP, 1, 1, &a, op));
    if (munmap(b, 4096)) exit(1);
    say("wake op unmapped", syscall(SYS_futex, &a, FUTEX_WAKE_OP_PRIVATE, 1, 1, b, op));
    if (a) exit(1);
}
// A fork can share a whole page table. The private update must still get its own page.
static void wake_op_fork(void) {
    size_t span = 2 << 20;
    void *p = mmap(NULL, 2 * span, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    int *shared = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_SHARED, -1, 0);
    if (p == MAP_FAILED || shared == MAP_FAILED) exit(1);
    int *own = (int *)(((unsigned long)p + span - 1) & ~(span - 1));
    *own = 7;
    *shared = 8;
    int child = fork(), st;
    if (child < 0) exit(1);
    if (!child) {
        unsigned op = FUTEX_OP(FUTEX_OP_ADD, 1, FUTEX_OP_CMP_EQ, 0);
        if (syscall(SYS_futex, shared, FUTEX_WAKE_OP, 1, 1, own, op) || *own != 8) _exit(1);
        if (syscall(SYS_futex, own, FUTEX_WAKE_OP, 1, 1, shared, op) || *shared != 9) _exit(1);
        _exit(0);
    }
    if (waitpid(child, &st, 0) != child || !WIFEXITED(st)) exit(1);
    printf("wake op fork: child %d, private %d, shared %d\n", WEXITSTATUS(st), *own, *shared);
    if (munmap(p, 2 * span) || munmap(shared, 4096)) exit(1);
}
static void jobs(void) {
    // The maker of a group ends while somebody in it is stopped.
    int p[2]; pipe(p); int m = fork(); if (!m) { int c = fork(); if (!c) { setpgid(0, 0), write(p[1], &(int){getpid()}, 4); for (;;) pause(); } setpgid(c, c), usleep(20000), kill(c, SIGSTOP), usleep(20000), _exit(0); }
    int c; read(p[0], &c, 4), waitpid(m, 0, 0), usleep(30000); char s = state_of(c); printf("stopped in a group nobody looks after: %s\n", s == '-' || s == 'Z' ? "gone" : "still there"); kill(c, 9); while (waitpid(-1, 0, WNOHANG) > 0);
    // Killed while its child has its memory.
    m = fork(); if (!m) { if (!vfork()) { struct timespec t = {2}; nanosleep(&t, 0); _exit(0); } _exit(0); } usleep(20000); double t = now(); kill(m, 9), waitpid(m, 0, 0), printf("killed in vfork: soon %d\n", now() - t < 1);
    int bad = 0; for (int i = 0; i < 300; i++) { int st; m = fork(); if (!m) for (;;) pause(); kill(m, SIGSTOP), kill(m, i % 2 ? SIGKILL : SIGCONT); if (i % 2) waitpid(m, &st, 0); else { usleep(300); bad += state_of(m) == 'T', kill(m, 9), waitpid(m, &st, 0); } } printf("a stop and then something else: %d stayed stopped\n", bad);
}
static char *const none[] = {0};
static void *starts(void *a) { if (a) pthread_barrier_wait(a); execl("/edges", "edges", "numbers", (char *)0); return 0; }
// Orphans of what came before end here too, so each case waits for its own child.
static pid_t own;
static void script(const char *line) { int f = open("/e/script", O_CREAT | O_WRONLY | O_TRUNC, 0755); write(f, line, strlen(line)), close(f); fflush(stdout); pid_t p = fork(); if (!p) { execl("/e/script", "script", "more", (char *)0); printf("%s\n", strerror(errno)), exit(0); } if (waitpid(p, 0, 0) != p) perror("its own child"); }
static void programs(void) {
    int st; fflush(stdout);
    if (!(own = fork())) { say("words from nowhere", execve("/edges", (char **)-1, none)), exit(0); } waitpid(own, 0, 0);
    if (!(own = fork())) { pthread_t t; pthread_create(&t, 0, starts, 0); pause(); } waitpid(own, 0, 0);
    int ended = 0; for (int i = 0; i < 40; i++) { int p = fork(); if (!p) { dup2(open("/dev/null", O_WRONLY), 1); pthread_barrier_t b; pthread_barrier_init(&b, 0, 3); pthread_t t; pthread_create(&t, 0, starts, &b), pthread_create(&t, 0, starts, &b), pthread_barrier_wait(&b); for (;;) pause(); } for (int k = 0; k < 2000; k++) { if (waitpid(p, &st, WNOHANG) == p) { ended += WIFEXITED(st) && WEXITSTATUS(st) == 0, p = 0; break; } usleep(1000); } if (p) kill(p, 9); }
    printf("two threads start a program at once: %d of 40 fine\n", ended);
    script("#!/edges\targs\n"), script("#!/edges args  \n"), script("#! \t/edges  a b \t\n");
    // Many words and little room for a stack.
    static char big[4][30001]; char *v[8] = {"edges", "quiet"}; for (int i = 0; i < 4; i++) memset(big[i], 'x', 30000), v[2 + i] = big[i];
    if (!(own = fork())) { struct rlimit l = {256 << 10, 256 << 10}; setrlimit(RLIMIT_STACK, &l), execve("/edges", v, none), say("120 KB of words", -1), exit(0); } waitpid(own, &st, 0); printf("120 KB of words, little stack: %s %d\n", WIFEXITED(st) ? "ended" : "killed", WIFEXITED(st) ? WEXITSTATUS(st) : WTERMSIG(st));
    char *w[12] = {"edges", "quiet"}; for (int i = 0; i < 8; i++) w[2 + i] = big[i % 4];
    if (!(own = fork())) { struct rlimit l = {256 << 10, 256 << 10}; setrlimit(RLIMIT_STACK, &l), say("240 KB", execve("/edges", w, none)), exit(0); } waitpid(own, 0, 0);
}

// ---- sockets
// Ubuntu's Linux keeps lists of them in modules, see test/programs/diag.c.
static void modules(void) { static const char *m[] = {"inet_diag", "tcp_diag", "udp_diag", "raw_diag", "unix_diag"}; char p[60]; for (int i = 0; i < 5; i++) { sprintf(p, "/modules/%s.ko", m[i]); int f = open(p, O_RDONLY); if (f >= 0) syscall(313, f, "", 0), close(f); } }
static struct sockaddr_in at(const char *to, int port) { struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port)}; inet_pton(AF_INET, to, &a.sin_addr); return a; }
static int pair(int port, int *l, int *c, int accepts) { struct sockaddr_in a = at("127.0.0.1", port); int one = 1; *l = socket(AF_INET, SOCK_STREAM, 0), setsockopt(*l, SOL_SOCKET, SO_REUSEADDR, &one, 4), bind(*l, (void *)&a, sizeof a), listen(*l, 9), *c = socket(AF_INET, SOCK_STREAM, 0), connect(*c, (void *)&a, sizeof a); return accepts ? accept(*l, 0, 0) : -1; }
static void breaks(int s) { struct linger g = {1, 0}; setsockopt(s, SOL_SOCKET, SO_LINGER, &g, sizeof g), close(s); }
static void patience(int s, int ms) { struct timeval t = {ms / 1000, ms % 1000 * 1000}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); }
static int asks(int s, int type, int flags, const char *to, int bits, const char *next) {
    struct { struct nlmsghdr h; struct rtmsg r; struct rtattr a; struct in_addr to; struct rtattr b; int link; struct rtattr c; struct in_addr from; } q = {.r = {.rtm_family = AF_INET, .rtm_dst_len = bits, .rtm_table = RT_TABLE_MAIN, .rtm_protocol = RTPROT_STATIC, .rtm_scope = RT_SCOPE_LINK, .rtm_type = RTN_UNICAST}, .a = {8, RTA_DST}, .b = {8, RTA_OIF}, .link = 1, .c = {8, RTA_PREFSRC}};
    inet_pton(AF_INET, to, &q.to), inet_pton(AF_INET, next, &q.from), q.h = (struct nlmsghdr){sizeof q, type, NLM_F_REQUEST | NLM_F_ACK | flags}; send(s, &q, sizeof q, 0); struct { struct nlmsghdr h; struct nlmsgerr e; char more[200]; } r; recv(s, &r, sizeof r, 0); return errno = -r.e.error, r.e.error ? -1 : 0;
}
static void sockets(void) {
    modules();
    int l, c, a, one = 1; char b[200]; struct sockaddr_in n = {0}; socklen_t len = sizeof n; ioctl(socket(AF_INET, SOCK_DGRAM, 0), 0x8914, &(struct { char name[16]; short flags, rest[11]; }){"lo", 1});
    pair(7201, &l, &c, 0), usleep(20000), breaks(c), usleep(20000), a = accept(l, (void *)&n, &len), printf("a connection broken off before accept: %s, from %s\n", a >= 0 ? "handed out" : strerror(errno), inet_ntoa(n.sin_addr)), say("reading it", recv(a, b, 9, 0)), close(a), close(l);
    a = pair(7202, &l, &c, 1), send(a, "hello", 5, 0); if (!(own = fork())) { usleep(50000), breaks(a), exit(0); } close(a), say("all of 100 bytes, and then it breaks", recv(c, b, 100, MSG_WAITALL)), say("the next read says why", recv(c, b, 100, 0)), waitpid(own, 0, 0), close(c), close(l);
    a = pair(7203, &l, &c, 1), patience(a, 2000); double t = now(); send(c, "x", 1, MSG_MORE); long r = recv(a, b, 9, 0); t = now() - t; printf("more to come, but nothing does: %ld byte, %s\n", r, t > 0.15 && t < 0.6 ? "after a moment" : "at another time"); if (t <= 0.15 || t >= 0.6) printf("  %.3f\n", t);
    setsockopt(c, IPPROTO_TCP, TCP_CORK, &one, 4), t = now(), send(c, "yz", 2, 0), r = recv(a, b, 9, 0), t = now() - t, printf("corked: %ld bytes, %s\n", r, t > 0.15 && t < 0.6 ? "after a moment" : "at another time"), close(a), close(c), close(l);
    struct sockaddr_in u = at("127.0.0.1", 7204); a = socket(AF_INET, SOCK_DGRAM, 0), bind(a, (void *)&u, sizeof u), sendto(a, "four", 4, 0, (void *)&u, sizeof u), patience(a, 300); struct iovec v = {b, 200}; struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1};
    say("errors of a socket that has none", recvmsg(a, &m, MSG_ERRQUEUE)), say("its datagram is still there", recv(a, b, 9, 0)), close(a);
    struct sockaddr_in two = at("127.0.0.2", 0), here = at("127.0.0.1", 0); a = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP), bind(a, (void *)&two, sizeof two), connect(a, (void *)&here, sizeof here), len = sizeof n, getsockname(a, (void *)&n, &len), printf("a raw socket keeps its address: %s\n", inet_ntoa(n.sin_addr)), close(a);
    // A list longer than the room for it.
    int many[300]; for (int i = 0; i < 300; i++) many[i] = socket(AF_INET, SOCK_DGRAM, 0), u.sin_port = 0, bind(many[i], (void *)&u, sizeof u);
    int s = socket(AF_NETLINK, SOCK_RAW, NETLINK_SOCK_DIAG), small = 8192; setsockopt(s, SOL_SOCKET, SO_RCVBUF, &small, 4), patience(s, 500); struct { struct nlmsghdr h; struct inet_diag_req_v2 q; } q = {{sizeof q, SOCK_DIAG_BY_FAMILY, NLM_F_REQUEST | NLM_F_DUMP}, {.sdiag_family = AF_INET, .sdiag_protocol = IPPROTO_UDP, .idiag_states = -1}}; send(s, &q, sizeof q, 0);
    static char big[1 << 16]; int told = 0, done = 0; while (!done && (r = recv(s, big, sizeof big, 0)) > 0) for (struct nlmsghdr *h = (void *)big; NLMSG_OK(h, r); h = NLMSG_NEXT(h, r)) if (h->nlmsg_type == NLMSG_DONE) done = 1; else told++;
    printf("a long list: %s, its end %d\n", told >= 300 ? "whole" : "cut", done), close(s); for (int i = 0; i < 300; i++) close(many[i]);
    s = socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE); say("a route", asks(s, RTM_NEWROUTE, NLM_F_CREATE | NLM_F_EXCL, "10.9.0.0", 16, "127.0.0.1")), say("the same again", asks(s, RTM_NEWROUTE, NLM_F_CREATE | NLM_F_EXCL, "10.9.0.0", 16, "127.0.0.1")), say("in its place", asks(s, RTM_NEWROUTE, NLM_F_CREATE | NLM_F_REPLACE, "10.9.0.0", 16, "127.0.0.1")), say("away", asks(s, RTM_DELROUTE, 0, "10.9.0.0", 16, "127.0.0.1")), say("again", asks(s, RTM_DELROUTE, 0, "10.9.0.0", 16, "127.0.0.1")), close(s);
    // Closed, while somebody is still aimed at it.
    struct sockaddr_un w = {AF_UNIX, "/e/gone"}; a = socket(AF_UNIX, SOCK_DGRAM, 0), bind(a, (void *)&w, sizeof w), c = socket(AF_UNIX, SOCK_DGRAM, 0), connect(c, (void *)&w, sizeof w), close(a), unlink("/e/gone"); int f = open("/proc/net/unix", O_RDONLY); r = 0; for (long k; (k = read(f, big + r, sizeof big - 1 - r)) > 0;) r += k; big[r] = 0; printf("a closed one in the list: %d\n", strstr(big, "/e/gone") != 0), close(f), close(c);
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "quiet")) return 5;
    if (argc > 1 && !strcmp(argv[1], "numbers")) { printf("started by a thread: the same number %d\n", (long)getpid() == syscall(SYS_gettid) && syscall(SYS_tgkill, getpid(), getpid(), 0) == 0); return 0; }
    if (argc > 1) { printf("a script gives"); for (int i = 1; i < argc; i++) printf(" [%s]", argv[i]); puts(""); return 0; }
    mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0);
    setvbuf(stdout, 0, _IOLBF, 0), mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0);
    names(), nameless(), descriptions(), times(), requeues(), wakes(), futex_flags(), wake_ops(), wake_op_fork(), jobs(), programs(), sockets();
    puts("edges end"), tcdrain(1);
}
