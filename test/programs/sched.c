// What programs ask about how their threads are scheduled, and the slack of timers. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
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
int main(void) {
    int s, p; struct sched_param q = {5}; struct timespec t; struct attr a; pthread_t th;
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
    puts("done"), tcdrain(1); return 0;
}
