// Timers that send signals: timer_create and its relatives. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
struct event { union { int i; void *p; } value; int signo, notify, tid, pad[11]; };
static long make(int clock, struct event *e, int *id) { return syscall(SYS_timer_create, clock, e, id); }
static long set(int id, int flags, long every, long first, struct itimerspec *old) { struct itimerspec n = {{every / 1000, every % 1000 * 1000000}, {first / 1000, first % 1000 * 1000000}}; return syscall(SYS_timer_settime, id, flags, &n, old); }
static long over(int id) { return syscall(SYS_timer_getoverrun, id); }
static volatile int hits, code, value, timer, overrun, by; static volatile long many;
static void on(int s, siginfo_t *i, void *u) { hits++, code = i->si_code, value = i->si_value.sival_int, timer = i->si_timerid, overrun = i->si_overrun, by = syscall(SYS_gettid); if (i->si_overrun > 0) many += i->si_overrun; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void rest(int ms) { double e = now() + ms; while (now() < e) usleep(2000); }
static int first_id; static void *waits(void *a) { *(volatile int *)a = syscall(SYS_gettid); for (;;) pause(); return 0; }
int main(int argc, char **argv) {
    int a, b, c, st; struct sigaction h = {.sa_sigaction = on, .sa_flags = SA_SIGINFO | SA_RESTART}; struct itimerspec t; struct event e = {.value.i = 1234, .signo = SIGUSR1};
    if (argc > 1) { say("another program has none", syscall(SYS_timer_gettime, atoi(argv[1]), &t)); return 0; }
    sigaction(SIGUSR1, &h, 0), sigaction(SIGALRM, &h, 0), sigaction(SIGRTMIN + 3, &h, 0);
    say("create", make(CLOCK_MONOTONIC, &e, &a)), say("another", make(CLOCK_REALTIME, &e, &b)), printf("numbers one apart %d\n", b - a), say("without an event", make(CLOCK_MONOTONIC, 0, &c));
    say("a bad clock", make(99, &e, &st)), e.signo = 99, say("a bad signal", make(CLOCK_MONOTONIC, &e, &st)), e.signo = SIGUSR1, e.notify = 77, say("a bad way", make(CLOCK_MONOTONIC, &e, &st)), e.notify = SIGEV_THREAD_ID, e.tid = 1 << 20, say("a bad thread", make(CLOCK_MONOTONIC, &e, &st)), e.notify = 0, say("nowhere", make(CLOCK_MONOTONIC, &e, (int *)8));
    // Once.
    say("not set", syscall(SYS_timer_gettime, a, &t)), printf("%ld %ld\n", (long)t.it_value.tv_nsec, (long)t.it_interval.tv_nsec), say("set", set(a, 0, 0, 50, 0)), syscall(SYS_timer_gettime, a, &t), printf("some left %d\n", t.it_value.tv_nsec > 10000000), rest(100), printf("hits %d, code %d, value %d, timer %d, overrun %d\n", hits, code, value, timer - a, overrun), syscall(SYS_timer_gettime, a, &t), printf("none left %ld\n", (long)t.it_value.tv_nsec);
    // Again and again, and stopped.
    hits = 0, say("every 20", set(a, 0, 20, 20, 0)), rest(210), printf("about ten %d\n", hits >= 8 && hits <= 11), say("stop", set(a, 0, 0, 0, &t)), printf("it was every %ld\n", (long)t.it_interval.tv_nsec), hits = 0, rest(60), printf("hits %d\n", hits);
    // At a time.
    struct timespec w; clock_gettime(CLOCK_REALTIME, &w); long ms = w.tv_sec * 1000 + w.tv_nsec / 1000000; hits = 0, say("at a time", set(b, TIMER_ABSTIME, 0, ms + 60, 0)), rest(30), printf("early %d", hits), rest(70), printf(", then %d\n", hits), say("in the past", set(b, TIMER_ABSTIME, 0, 1000, 0)), rest(20), printf("at once %d\n", hits);
    // Without an event: ALRM, and its own number.
    hits = 0, set(c, 0, 0, 20, 0), rest(50), printf("hits %d, its number %d\n", hits, value == c);
    // While blocked they count as one, and how many more there were is said.
    sigset_t s, o; sigemptyset(&s), sigaddset(&s, SIGUSR1), sigprocmask(SIG_BLOCK, &s, &o), hits = 0, set(a, 0, 10, 10, 0), rest(205), sigprocmask(SIG_SETMASK, &o, 0), st = overrun, c = over(a), set(a, 0, 0, 0, 0), printf("more %d, asked %d\n", st >= 15 && st <= 22, c == st || c == 0);
    // One that waits is gone when its timer is set again.
    sigprocmask(SIG_BLOCK, &s, 0), set(a, 0, 0, 5, 0), rest(20), set(a, 0, 0, 0, 0), hits = 0, sigprocmask(SIG_UNBLOCK, &s, 0), printf("hits %d\n", hits);
    // To one thread.
    pthread_t th; int tid = 0; pthread_create(&th, 0, waits, &tid); while (!*(volatile int *)&tid) usleep(1000); struct event f = {.value.i = 5, .signo = SIGRTMIN + 3, .notify = SIGEV_THREAD_ID, .tid = tid}; int d; say("to a thread", make(CLOCK_MONOTONIC, &f, &d)), hits = 0, set(d, 0, 0, 20, 0), rest(60), printf("hits %d, there %d\n", hits, by == tid);
    // None at all, only to look at.
    struct event g = {.notify = SIGEV_NONE}; int n; say("silent", make(CLOCK_MONOTONIC, &g, &n)), hits = 0, set(n, 0, 0, 40, 0), rest(20), syscall(SYS_timer_gettime, n, &t), printf("some left %d", t.it_value.tv_nsec > 0), rest(40), syscall(SYS_timer_gettime, n, &t), printf(", none %d, hits %d\n", t.it_value.tv_nsec == 0, hits);
    // Ignored for a while.
    signal(SIGUSR1, SIG_IGN), hits = 0, set(a, 0, 10, 10, 0), rest(60), sigaction(SIGUSR1, &h, 0), rest(60), printf("heard again %d\n", hits >= 3), set(a, 0, 0, 0, 0);
    // Waited for instead of handled.
    sigprocmask(SIG_BLOCK, &s, 0); siginfo_t i; set(a, 0, 0, 20, 0), st = sigwaitinfo(&s, &i), printf("got %d, code %d, value %d\n", st == SIGUSR1, i.si_code, i.si_value.sival_int), sigprocmask(SIG_UNBLOCK, &s, 0);
    // Read from a file. How many more there were is always 0 there on Linux.
    sigprocmask(SIG_BLOCK, &s, 0); int sf = signalfd(-1, &s, 0); struct signalfd_siginfo q; set(a, 0, 5, 5, 0), rest(60), st = read(sf, &q, sizeof q), set(a, 0, 0, 0, 0), printf("read %d, signal %d, code %d, value %d, timer %d\n", st, q.ssi_signo == SIGUSR1, q.ssi_code, q.ssi_int, q.ssi_tid - a), close(sf), signal(SIGUSR1, SIG_IGN), sigaction(SIGUSR1, &h, 0), sigprocmask(SIG_UNBLOCK, &s, 0);
    say("bad times", syscall(SYS_timer_settime, a, 0, &(struct itimerspec){{0, 2000000000}, {1, 0}}, 0)), say("no times", syscall(SYS_timer_settime, a, 0, 0, 0)), say("no such timer", set(999, 0, 0, 1, 0)), say("no such timer", over(999)), say("no such timer", syscall(SYS_timer_delete, 999)), say("a bad place", syscall(SYS_timer_gettime, a, 8));
    // Children and other programs have none.
    fflush(stdout); int p = fork(); if (!p) { say("a child has none", syscall(SYS_timer_gettime, a, &t)), fflush(stdout), _exit(0); } waitpid(p, &st, 0), p = fork(); if (!p) { char x[20]; make(CLOCK_MONOTONIC, &e, &n), sprintf(x, "%d", n), set(n, 0, 0, 1, 0), signal(SIGUSR1, SIG_DFL), sigprocmask(SIG_BLOCK, &s, 0), execl("/timers", "timers", x, (char *)0), _exit(1); } waitpid(p, &st, 0), printf("ended %d %d\n", WIFEXITED(st), WEXITSTATUS(st));
    say("delete", syscall(SYS_timer_delete, a)), say("again", syscall(SYS_timer_delete, a)), hits = 0, set(b, 0, 0, 10, 0), syscall(SYS_timer_delete, b), rest(30), printf("hits %d\n", hits);
    int made = 0, id; for (int k = 0; k < 200; k++) made += make(CLOCK_MONOTONIC, &e, &id) == 0; printf("two hundred %d\n", made); puts("done"), tcdrain(1); return 0;
}
