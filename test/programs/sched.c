// What programs ask about how their threads are scheduled, and the slack of timers. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
struct attr { uint32_t size, policy; uint64_t flags; int32_t nice; uint32_t priority; uint64_t runtime, deadline, period; uint32_t low, high; };
static long slack(void) { return prctl(PR_GET_TIMERSLACK); }
static void *thread(void *a) { printf("a thread's slack %ld, policy %ld, nice %d\n", slack(), syscall(SYS_sched_getscheduler, 0), getpriority(PRIO_PROCESS, 0)); prctl(PR_SET_TIMERSLACK, 777); setpriority(PRIO_PROCESS, 0, 7); return 0; }
// Which processors a thread may run on. Works on as many as there are, and prints the same for each.
static int n; static volatile int stop; static volatile unsigned long seen; static volatile int number;
static long pin(int id, unsigned long mask) { return syscall(SYS_sched_setaffinity, id, sizeof mask, &mask); }
static unsigned long may(int id) { unsigned long m[16] = {0}; long r = syscall(SYS_sched_getaffinity, id, sizeof m, m); return r < 0 ? 0 : m[0]; }
static int here(void) { unsigned c = 99, node = 99; syscall(SYS_getcpu, &c, &node, 0); return node ? 99 : c; }
static unsigned long where(int ms) { struct timespec a, b; unsigned long w = 0; clock_gettime(CLOCK_MONOTONIC, &a); do { w |= 1ul << here(); if (rand() % 64 == 0) usleep(100); clock_gettime(CLOCK_MONOTONIC, &b); } while ((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000 < ms); return w; }
static void *roams(void *a) { number = syscall(SYS_gettid); while (!stop) seen |= 1ul << here(); return 0; }
static long used(int pid) { char f[64], b[512] = ""; long u = 0, k = 0; snprintf(f, 64, "/proc/%d/stat", pid); int d = open(f, O_RDONLY); read(d, b, 511), close(d); sscanf(strrchr(b, ')') + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %ld %ld", &u, &k); return u + k; }
static void pins(void) {
    unsigned long all = may(0); n = __builtin_popcountl(all); int bad = 0, s, last = n - 1; printf("may run everywhere %d\n", n > 1 && all == (1ul << n) - 1);
    for (int k = 0; k < 40; k++) { int c = k % n; bad += pin(0, 1ul << c) != 0 || here() != c || may(0) != 1ul << c || (k < n && where(20) != 1ul << c); } printf("one after another, wrong %d\n", bad);
    pthread_t t; stop = 0, seen = 0, pthread_create(&t, 0, roams, 0); while (!number) usleep(1000); usleep(20000), printf("a new thread stays %d\n", seen == 1ul << (39 % n)); say("another thread", pin(number, 1)), usleep(20000), seen = 0, usleep(20000), printf("it went %d\n", seen == 1), stop = 1, pthread_join(t, 0);
    fflush(stdout); int p = fork(); if (!p) { char l[200]; FILE *f = fopen("/proc/self/status", "r"); while (fgets(l, 200, f)) if (!strncmp(l, "Cpus_allowed_list", 17)) printf("a child: %s", atoi(l + 18) == 39 % n ? "the same\n" : l); exit(may(0) != 1ul << (39 % n)); } waitpid(p, &s, 0), printf("ended with %d\n", s);
    say("none", pin(0, 0)), say("one that isn't there", pin(0, 1ul << 60)), say("with one that is", pin(0, 1ul << 60 | 1)), printf("only that %d\n", may(0) == 1), say("nobody", pin(99999, 1)), say("half a word", syscall(SYS_sched_setaffinity, 0, 1, &all)), say("too short", syscall(SYS_sched_getaffinity, 0, 1, &all)), say("odd", syscall(SYS_sched_getaffinity, 0, 9, &all)), say("from nowhere", syscall(SYS_sched_setaffinity, 0, 8, 8));
    // Four that never sleep, all on the last processor: they share it, and the others stay free.
    int kid[4]; long t0[4], sum = 0, least = 1 << 30; pin(0, 1); for (int i = 0; i < 4; i++) { kid[i] = fork(); if (!kid[i]) { pin(0, 1ul << last); for (;;); } } usleep(100000); for (int i = 0; i < 4; i++) t0[i] = used(kid[i]); usleep(1000000); for (int i = 0; i < 4; i++) { long u = used(kid[i]) - t0[i]; sum += u, least = u < least ? u : least; } if (sum > 70 && sum < 115 && least > 10) puts("four share one"); else printf("WRONG: all %ld, the least %ld\n", sum, least);
    // Let them go, and they use what there is.
    for (int i = 0; i < 4; i++) pin(kid[i], all), t0[i] = used(kid[i]); usleep(500000), sum = 0; for (int i = 0; i < 4; i++) sum += used(kid[i]) - t0[i], kill(kid[i], 9), waitpid(kid[i], &s, 0); if (sum > 65) puts("more when let go"); else printf("WRONG: %ld when let go\n", sum);
    // Woken from another processor, again and again.
    int go[2], back[2]; pipe(go), pipe(back); p = fork(); if (!p) { pin(0, 1ul << last); char c; int wrong = 0; while (read(go[0], &c, 1) == 1 && c) wrong += here() != last, write(back[1], &c, 1); exit(wrong != 0); } pin(0, 1); char c = 1; for (int i = 0; i < 20000; i++) write(go[1], &c, 1), read(back[0], &c, 1); c = 0, write(go[1], &c, 1), waitpid(p, &s, 0), printf("woken elsewhere, wrong %d\n", s);
    p = fork(); if (!p) { setuid(1000), say("another's", pin(1, 1)), say("may look", may(1) != 0), exit(0); } waitpid(p, &s, 0), pin(0, all), printf("everywhere again %d\n", may(0) == all);
}
// `sched two` shows the times.
// Two threads that sleep are woken one right after the other. Each must run soon, also when both wake-ups find the same idle
// processor. Only a few may be late, for a host that has other things to do.
static int bells[2]; static volatile long woke[2], rung; static volatile int over, busy;
static long stamp(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000l + t.tv_nsec; }
static void *sleeper(void *a) { long i = (long)a; for (int seen_ = 0; !over; ) { syscall(SYS_futex, &bells[i], 0, seen_, 0, 0, 0); int now = __atomic_load_n(&bells[i], __ATOMIC_ACQUIRE); if (now != seen_) { seen_ = now, woke[i] = stamp(); if (!i && busy) while (stamp() - woke[0] < 2000000) {} } } return 0; }
static int longer(const void *a, const void *b) { long x = *(long *)a, y = *(long *)b; return x < y ? -1 : x > y; }
static void two(int show) {
    enum { ROUNDS = 2400 }; static long late[2][ROUNDS]; pthread_t t[2]; pin(0, -1ul), over = 0; for (long i = 0; i < 2; i++) pthread_create(&t[i], 0, sleeper, (void *)i); usleep(20000);
    // Once both go back to sleep at once, and once the first stays busy: then nobody else will run the second where it waits.
    for (busy = 0; busy < 2; busy++) {
        int rounds = busy ? ROUNDS / 6 : ROUNDS, many[2], tries = 0;
        // A host that takes the processors away does so for a while. What the kernel does wrong it does each time.
        do { many[0] = many[1] = 0; for (int k = 0; k < rounds; k++) {
            woke[0] = woke[1] = 0, rung = stamp(); for (int i = 0; i < 2; i++) __atomic_add_fetch(&bells[i], 1, __ATOMIC_RELEASE), syscall(SYS_futex, &bells[i], 1, 1, 0, 0, 0);
            while (!woke[0] || !woke[1]) if (stamp() - rung > 100000000) break; for (int i = 0; i < 2; i++) late[i][k] = (woke[i] ? woke[i] : stamp()) - rung, many[i] += late[i][k] > 1000000;
            // Pauses of all lengths, so idle processors are in every state: looking, halting, halted.
            // They begin when the first is done, also where the second only runs after it: a processor that halts for longer wakes later.
            long until = stamp(); if (busy && until < woke[0] + 2000000) until = woke[0] + 2000000; until += k * 7919l % 300000; while (stamp() < until) {}
        } } while ((many[0] > rounds / 50 || (many[1] > rounds / 50 && (sysconf(_SC_NPROCESSORS_ONLN) > 2 || !busy))) && ++tries < 4);
        for (int i = 0; i < 2; i++) qsort(late[i], rounds, 8, longer);
        printf("two woken in a row%s: the first late %d, the second late %d\n", busy ? ", the first stays busy" : "", many[0] > rounds / 50, sysconf(_SC_NPROCESSORS_ONLN) > 2 || !busy ? many[1] > rounds / 50 : 0);
        if (show) for (int i = 0; i < 2; i++) printf("(%s: middle %ld ns, 1 in 100 over %ld, 1 in 1000 over %ld, over a millisecond %d)\n", i ? "second" : "first", late[i][rounds / 2], late[i][rounds - rounds / 100], late[i][rounds - 1 - rounds / 1000], many[i]);
    }
    over = 1; for (int i = 0; i < 2; i++) __atomic_add_fetch(&bells[i], 1, __ATOMIC_RELEASE), syscall(SYS_futex, &bells[i], 1, 1, 0, 0, 0), pthread_join(t[i], 0);
}

// Threads that compute all the time, twice as many as processors and one more, and one that sleeps 5 ms and then works for
// less than its share. It must not wait for the others' turns, and they must all get on.
static volatile int crowd_over; static struct { volatile long n; char apart[120]; } crowd_did[2 * 256 + 1];
static void *crowd(void *a) { while (!crowd_over) crowd_did[(long)a].n++; return 0; }
static int short_late(int show, int *out) {
    int many = 2 * sysconf(_SC_NPROCESSORS_ONLN) + 1, late = 0, rounds = 200; pthread_t t[2 * 256 + 1]; if (many > 2 * 256 + 1) many = 2 * 256 + 1; crowd_over = 0;
    for (long i = 0; i < many; i++) crowd_did[i].n = 0, pthread_create(&t[i], 0, crowd, (void *)i);
    usleep(100000); long at = stamp(), from = at;
    for (int i = 0; i < rounds; i++) { at += 5000000; struct timespec u = {at / 1000000000, at % 1000000000}; while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &u, 0)) {} late += stamp() - at > 6000000; long until = stamp() + 500000; while (stamp() < until) {} if (stamp() > at + 5000000) at = stamp(); }
    long took = stamp() - from + 100000000, all = 0; crowd_over = 1; long least = crowd_did[0].n, most = least; for (int i = 0; i < many; i++) { pthread_join(t[i], 0); long n = crowd_did[i].n; all += n; if (n < least) least = n; if (n > most) most = n; }
    *out = least < most / 8; if (show) printf("(late %d of %d, least %ld, most %ld, together %ld in a ms)\n", late, rounds, least, most, all / (took / 1000000)); return late > rounds / 5;
}
static void short_one(int show) { int out, late = short_late(show, &out); printf("a short one among many: late %d, kept out %d\n", late, out); }

// `sched fresh`: a thread that is woken must not go to a busy processor while others are idle, also when those clear memory
// for a program that fills fresh one: the first one after its own above all. Both threads run last on that. One is woken and
// stays busy, most likely right there, and then the other, which must go elsewhere.
static int f_bell[2]; static volatile int f_got[2], f_cpu[2], f_id[2], f_busy, f_let, f_full, f_dirty, f_enough;
static void *f_wakes(void *a) { long i = (long)a; f_id[i] = syscall(SYS_gettid); for (int seen_ = 0;;) { syscall(SYS_futex, &f_bell[i], 0, seen_, 0, 0, 0); int now = __atomic_load_n(&f_bell[i], __ATOMIC_ACQUIRE); if (now == seen_) continue; seen_ = now; if (now < 0) return 0; f_cpu[i] = here(), __atomic_store_n(&f_got[i], now, __ATOMIC_RELEASE); if (!i && f_busy) while (f_let != now) f_cpu[0] = here(); } }
static void *f_fills(void *a) { unsigned long first[2] = {1}; syscall(SYS_sched_setaffinity, 0, sizeof first, first); size_t size = (size_t)a; volatile long *p = mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); for (size_t i = 0; i < size / 8 && !f_enough; i += 512) { if (p[i] | p[i + 200] | p[i + 511]) f_dirty++; p[i] = p[i + 200] = p[i + 511] = -1; } munmap((void *)p, size); f_full = 1; return 0; }
static void f_rings(int i, int v) { __atomic_store_n(&f_bell[i], v, __ATOMIC_RELEASE), syscall(SYS_futex, &f_bell[i], 1, 1, 0, 0, 0); }
static void f_may(int i, unsigned long where_) { unsigned long set[2] = {where_}; syscall(SYS_sched_setaffinity, f_id[i], sizeof set, set); }
static void f_waits(long ns) { long until = stamp() + ns; while (stamp() < until) {} }
// Returns in how many rounds the second met the busy one. That moves away then, so it says all the time where it is.
static int f_round(size_t size, int *many) {
    pthread_t t[3]; int met = 0, v = 0, n = sysconf(_SC_NPROCESSORS_ONLN); unsigned long all = (1ul << n) - 1, last[2] = {1ul << (n - 1)}, any[2] = {all}; syscall(SYS_sched_setaffinity, 0, sizeof last, last); long end = stamp() + 35000000000; f_full = f_enough = f_id[0] = f_id[1] = 0, *many = 0; for (long i = 0; i < 2; i++) f_bell[i] = f_got[i] = 0, pthread_create(&t[i], 0, f_wakes, (void *)i); while (!f_id[0] || !f_id[1]) usleep(1000); usleep(20000); if (size) pthread_create(&t[2], 0, f_fills, (void *)size);
    for (int k = 0; size ? !f_full && stamp() < end : k < 300; k++) {
        int place = 1;
        f_busy = 0, v++; for (int i = 0; i < 2; i++) { f_may(i, 1ul << place), f_rings(i, v); while (f_got[i] != v) sched_yield(); } f_waits(20000); for (int i = 0; i < 2; i++) f_may(i, all);
        f_waits(20000 + k * 7919l % 150000), f_busy = 1, f_rings(0, ++v); while (f_got[0] != v) sched_yield(); f_waits(30000);
        f_rings(1, v); while (f_got[1] != v) sched_yield(); met += f_cpu[1] == f_cpu[0], ++*many, f_let = v; f_waits(20000);
    }
    f_enough = 1; for (int i = 0; i < 2; i++) f_rings(i, -1), pthread_join(t[i], 0); if (size) pthread_join(t[2], 0); syscall(SYS_sched_setaffinity, 0, sizeof any, any); return met;
}
static void fresh(int show) {
    int many[2] = {1, 1}, got[2] = {0}; long all = sysconf(_SC_PHYS_PAGES) * 4096l; if (sysconf(_SC_NPROCESSORS_ONLN) > 3) got[0] = f_round(all / 8 * 5, &many[0]), got[1] = f_round(0, &many[1]);
    printf("woken on a busy processor: beside one that fills memory %d, alone %d, fresh memory wasn't empty %d\n", got[0] > many[0] / 2000 + 2, got[1] > 2, f_dirty); if (show) printf("(%d of %d, %d of %d)\n", got[0], many[0], got[1], many[1]);
}

// The priority of reads and writes: which there are, whose may be changed, and who gets it from whom.
static long io_get(int kind, int who) { return syscall(SYS_ioprio_get, kind, who); }
static long io_set(int kind, int who, int v) { return syscall(SYS_ioprio_set, kind, who, v); }
static void *io_thread(void *a) { say("a thread's io priority", io_get(1, 0)), say("set", io_set(1, 0, 2 << 13 | 1)), say("is", io_get(1, 0)); return 0; }
static void io_priorities(void) {
    int s, v[] = {0, 7, 8, 1 << 13 | 7, 1 << 13 | 8, 2 << 13, 2 << 13 | 15, 2 << 13 | 8191, 3 << 13, 3 << 13 | 7, 4 << 13, 7 << 13, -1, 1 << 16 | 2 << 13 | 3}; pthread_t t; setpgid(0, 0);
    say("io priority", io_get(1, 0)), say("of the group", io_get(2, 0)), say("no such kind", io_get(0, 0)), say("no such kind", io_set(4, 0, 0)), say("nobody", io_get(1, 99999)), say("no group", io_get(2, 99999)), say("no user", io_get(3, 99999)), say("nobody", io_set(1, 99999, 0)), say("nobody, and no such class", io_set(1, 99999, 7 << 13));
    for (int i = 0; i < sizeof v / 4; i++) { io_set(1, 0, 2 << 13 | 6); long r = io_set(1, 0, v[i]); printf("io priority %#x: %ld, then %#lx, the group %#lx\n", v[i], r, io_get(1, 0), io_get(2, 0)); }
    io_set(1, 0, 0); for (int n = 0; n < 20; n += 6) setpriority(PRIO_PROCESS, 0, n), printf("nice %d: %#lx\n", n, io_get(2, 0)); setpriority(PRIO_PROCESS, 0, 0);
    io_set(1, 0, 2 << 13 | 3), fflush(stdout); int p = fork(); if (!p) { say("a child's", io_get(1, 0)), io_set(1, 0, 3 << 13), say("changed", io_get(1, 0)), say("the best", io_get(2, 0)), fflush(stdout), _exit(0); } waitpid(p, &s, 0), say("the parent's", io_get(1, 0));
    pthread_create(&t, 0, io_thread, 0), pthread_join(t, 0), say("still", io_get(1, 0)), say("the group's", io_set(2, 0, 2 << 13 | 5)), say("is", io_get(1, 0)), fflush(stdout);
    p = fork(); if (!p) { setuid(1000), say("a user's", io_get(1, 0)), say("best effort", io_set(1, 0, 2 << 13)), say("real time", io_set(1, 0, 1 << 13)), say("another's", io_set(1, 1, 2 << 13)), say("looks", io_get(1, 1) >= 0), say("root's", io_set(3, 0, 2 << 13)), say("by number", io_set(3, 1000, 2 << 13 | 2)), say("is", io_get(3, 0)), fflush(stdout), _exit(0); } waitpid(p, &s, 0), io_set(1, 0, 0);
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "two")) { two(1), tcdrain(1); return 0; }
    if (argc > 1 && !strcmp(argv[1], "fresh")) { fresh(1), tcdrain(1); return 0; }
    if (argc > 1 && !strcmp(argv[1], "short")) { short_one(1), tcdrain(1); return 0; }
    if (argc > 1) { printf("%s: slack %ld\n", argv[1], slack()); return 0; }
    int s, p; struct sched_param q = {5}; struct timespec t; struct attr a; pthread_t th;
    short_one(0);
    say("policy", syscall(SYS_sched_getscheduler, 0)), say("of itself by number", syscall(SYS_sched_getscheduler, getpid())), say("of nobody", syscall(SYS_sched_getscheduler, 99999)), say("negative", syscall(SYS_sched_getscheduler, -1));
    say("priority", syscall(SYS_sched_getparam, 0, &q)), printf("%d\n", q.sched_priority), say("of nobody", syscall(SYS_sched_getparam, 99999, &q)), say("nowhere", syscall(SYS_sched_getparam, 0, 0)), say("a bad place", syscall(SYS_sched_getparam, 0, 8));
    for (int i = 0; i < 8; i++) printf("%d: %ld to %ld\n", i, syscall(SYS_sched_get_priority_min, i), syscall(SYS_sched_get_priority_max, i));
    q.sched_priority = 0; int keep[] = {SCHED_BATCH, SCHED_IDLE, SCHED_OTHER}; for (int i = 0; i < 3; i++) say("set", syscall(SYS_sched_setscheduler, 0, keep[i], &q)), say("is", syscall(SYS_sched_getscheduler, 0));
    q.sched_priority = 1, say("a priority without one", syscall(SYS_sched_setscheduler, 0, SCHED_OTHER, &q)), say("unknown", syscall(SYS_sched_setscheduler, 0, 77, &q)), q.sched_priority = 0, say("setparam", syscall(SYS_sched_setparam, 0, &q)), q.sched_priority = 3, say("setparam", syscall(SYS_sched_setparam, 0, &q));
    memset(&a, 0x55, sizeof a), say("getattr", syscall(SYS_sched_getattr, 0, &a, 48, 0)), printf("size %u, policy %u, flags %lu, nice %d, priority %u\n", a.size, a.policy, (long)a.flags, a.nice, a.priority), say("too short", syscall(SYS_sched_getattr, 0, &a, 20, 0)), say("flags", syscall(SYS_sched_getattr, 0, &a, 48, 1));
    say("nice", getpriority(PRIO_PROCESS, 0)), say("set", setpriority(PRIO_PROCESS, 0, 5)), printf("raw %ld\n", syscall(SYS_getpriority, PRIO_PROCESS, 0)), say("too much", setpriority(PRIO_PROCESS, 0, 99)), printf("raw %ld\n", syscall(SYS_getpriority, PRIO_PROCESS, 0)), say("less", setpriority(PRIO_PROCESS, 0, -30)), printf("raw %ld\n", syscall(SYS_getpriority, PRIO_PROCESS, 0)), say("of a group", setpriority(PRIO_PGRP, 0, 3)), printf("raw %ld\n", syscall(SYS_getpriority, PRIO_USER, 0)), say("unknown", setpriority(9, 0, 3)), say("nobody", setpriority(PRIO_PROCESS, 99999, 3));
    printf("slack %ld\n", slack()), say("set", prctl(PR_SET_TIMERSLACK, 1234)), printf("slack %ld\n", slack()), fflush(stdout), p = fork(); if (!p) { printf("a child's slack %ld, nice %d\n", slack(), getpriority(PRIO_PROCESS, 0)), prctl(PR_SET_TIMERSLACK, 99), prctl(PR_SET_TIMERSLACK, 0), printf("back to %ld\n", slack()), fflush(stdout), _exit(0); } waitpid(p, &s, 0);
    pthread_create(&th, 0, thread, 0), pthread_join(th, 0), printf("still %ld, nice %d\n", slack(), getpriority(PRIO_PROCESS, 0)), prctl(PR_SET_TIMERSLACK, 0), printf("the usual again %ld\n", slack());
    int policy = 9; struct sched_param sp = {9}; printf("pthread_getschedparam %d", pthread_getschedparam(pthread_self(), &policy, &sp)), printf(", %d %d\n", policy, sp.sched_priority);
    fflush(stdout), p = fork(); if (!p) { setpriority(PRIO_PROCESS, 0, 0), setuid(1000), say("a user goes down", setpriority(PRIO_PROCESS, 0, 4)), say("and up", setpriority(PRIO_PROCESS, 0, 2)), say("another's", setpriority(PRIO_PROCESS, 1, 19)), say("may look", getpriority(PRIO_PROCESS, 1)), say("may ask", syscall(SYS_sched_getscheduler, 1)), fflush(stdout), _exit(0); } waitpid(p, &s, 0);
    // Nice values decide who gets a processor that isn't enough for all: 5 steps are about three times as much.
    int kid[8]; mkdir("/proc", 0755); long t0[2] = {0}, tck = sysconf(_SC_CLK_TCK); mount("proc", "/proc", "proc", 0, 0), setpriority(PRIO_PROCESS, 0, 0); for (int i = 0; i < 8; i++) { kid[i] = fork(); if (!kid[i]) { setpriority(PRIO_PROCESS, 0, i % 2 ? 5 : 0); for (;;); } } usleep(200000);
    for (int round = 0; round < 2; round++) { for (int i = 0; i < 8; i++) { char f[64], b[512] = ""; long u = 0, k = 0, n = 0; snprintf(f, 64, "/proc/%d/stat", kid[i]); int d = open(f, O_RDONLY); read(d, b, 511), close(d); char *c = strrchr(b, ')'); sscanf(c + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %ld %ld %*d %*d %*d %ld", &u, &k, &n); t0[i % 2] += round ? u + k : -(u + k); if (round && i < 2) printf("nice in /proc %ld\n", n); } if (!round) usleep(2500000); }
    double share = (double)t0[0] / (t0[1] + 1); if (share > 2 && share < 4.6) puts("three times as much"); else printf("WRONG: 5 steps gave %.2f times as much\n", share); for (int i = 0; i < 8; i++) kill(kid[i], 9), waitpid(kid[i], &s, 0);
    // The slack stays with a program that starts another, in the same process and through a child, with no environment.
    fflush(stdout), p = fork(); if (!p) { char *none[] = {0}; prctl(PR_SET_TIMERSLACK, 50003); if (!fork()) execle("/proc/self/exe", "sched", "after fork and exec", (char *)0, none), _exit(1); wait(&s), execle("/proc/self/exe", "sched", "after exec", (char *)0, none), _exit(1); } waitpid(p, &s, 0);
    io_priorities(), short_one(0), two(0), pins(), puts("done"), tcdrain(1); return 0;
}
