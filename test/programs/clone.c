// clone3 and clone: whose child it is, what it is told with, and what they refuse. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#ifndef CLONE_CLEAR_SIGHAND
#define CLONE_CLEAR_SIGHAND 0x100000000ull
#endif
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
struct list { uint64_t flags, pidfd, child_tid, parent_tid, exit_signal, stack, stack_size, tls, set_tid, set_tid_size, cgroup, more[4]; };
static long c3(struct list l, long size) { return syscall(435, &l, size); }
static long refused(const char *what, struct list l, long size) { long p = c3(l, size); if (!p) _exit(66); say(what, p); return p; }
static long old(long flags, void *stack, int *ptid, int *ctid) { long p = syscall(SYS_clone, flags, stack, ptid, ctid, 0); return p; }
static volatile int got[65];
static void hit(int s) { got[s]++; }
// Starting programs in the maker's memory without waiting for each: its number is cleared once it has let go of that.
#define MANY 300
static volatile int number[MANY]; static char stacks[MANY][8192] __attribute__((aligned(16))); static int gate[2];
static int run(void *a) { char **v = a; if (v[2] && !strcmp(v[2], "late")) usleep(50000); execve(v[0], v + 1, 0); _exit(77); }
// What `clone` of the library ends up in. From musl 1.2.5 on, `clone` itself refuses CLONE_CHILD_CLEARTID.
extern int __clone(int (*)(void *), void *, int, void *, ...);
static long start(int i, char **v) { number[i] = 1; return __clone(run, stacks[i + 1], CLONE_VM | CLONE_CHILD_CLEARTID | SIGCHLD, v, 0, 0, (int *)&number[i]); }
static int let_go(volatile int *at) { struct timespec t = {5}; int v; while ((v = *at)) if (syscall(SYS_futex, at, 0 /* wait */, v, &t, 0, 0) && errno == ETIMEDOUT) return 0; return 1; }
static void at_once(void) {
    int s, good = 0, ended = 0; pipe(gate); char *waits[] = {"/clone", "clone", "waits", "x", 0}, *none[] = {"/none", "none", 0}, *quick[] = {"/clone", "clone", "quick", "x", 0}, *late[] = {"/clone", "clone", "late", "x", 0}, c = 0;
    dup2(gate[0], 9); long p = start(0, waits); printf("let go %d, ", let_go(number)), printf("and runs %d, ", waitpid(p, &s, WNOHANG) == 0), write(gate[1], "g", 1), waitpid(p, &s, 0), printf("ended %d\n", WEXITSTATUS(s));
    p = start(0, none), printf("no such program: let go %d, ", let_go(number)), waitpid(p, &s, 0), printf("ended %d\n", WEXITSTATUS(s));
    for (int i = 0; i < MANY; i++) if (start(i, quick) < 0) say("start", -1); for (int i = 0; i < MANY; i++) good += let_go(number + i); while (waitpid(-1, &s, 0) > 0) ended += WEXITSTATUS(s) == 6; printf("many: let go %d, ended %d\n", good, ended);
    p = fork(); if (!p) { dup2(gate[1], 9), start(0, late), _exit(0); } waitpid(p, &s, 0), printf("its maker is gone, "), read(gate[0], &c, 1), printf("it says %c\n", c); while (waitpid(-1, &s, 0) > 0);
    // In memory shared by a file only, nobody is left who uses the same memory.
    int *n = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); n[0] = n[1] = 7;
    p = c3((struct list){.flags = CLONE_CHILD_CLEARTID, .exit_signal = SIGCHLD, .child_tid = (long)n}, 88); if (!p) _exit(0); waitpid(p, &s, 0);
    p = c3((struct list){.flags = CLONE_CHILD_CLEARTID, .exit_signal = SIGCHLD, .child_tid = (long)(n + 1)}, 88); if (!p) execve(quick[0], quick + 1, 0); waitpid(p, &s, 0), printf("alone: %d after the end, %d after execve\n", n[0], n[1]);
}
// A group whose processes keep forking is killed as a whole: nobody may get away, also not a child that is just being made.
// And a signal never makes a fork fail. The library blocks signals while it forks, all but SIGKILL, so SIGTERM is tried without it.
static void ticks(int sig) {}
static void killed_together(void) {
    int x, away = 0; signal(SIGCHLD, SIG_DFL), srand(1);
    for (int round = 0; round < 60; round++) {
        int g = fork(); if (!g) { setpgid(0, 0); for (int i = 0; i < 3; i++) if (!fork()) for (;;) { int k = round % 2 ? fork() : syscall(SYS_fork); if (!k) pause(); if (k > 0 && rand() % 4 == 0) kill(k, 9), waitpid(k, &x, 0); usleep(50); } pause(); }
        setpgid(g, g), usleep(500 + rand() % 3000), kill(-g, round % 2 ? SIGKILL : SIGTERM); int all = 0;
        for (int t = 0; t < 400 && !all; t++) { int r; while ((r = waitpid(-1, &x, WNOHANG)) > 0); all = r < 0; if (!all) usleep(1000); }
        if (!all) { away++, kill(-g, 9); while (waitpid(-1, &x, 0) > 0); }
    }
    printf("a group killed 60 times, somebody got away: %d\n", away);
    struct sigaction a = {.sa_handler = ticks}; sigaction(SIGALRM, &a, 0); ualarm(200, 200); int failed = 0; for (int i = 0; i < 300; i++) { int k = fork(); if (!k) _exit(0); if (k < 0) failed++; while (k > 0 && waitpid(k, &x, 0) < 0); } ualarm(0, 0), printf("forks a signal made fail: %d\n", failed);
}
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    int s, p[2]; long pid; char b[16]; extern char **environ;
    if (argc > 2) { char c; if (*argv[1] == 'w') read(9, &c, 1); if (*argv[1] == 'l') write(9, "l", 1); return 6; }
    if (argc > 1) { struct sigaction a; sigaction(SIGUSR1, 0, &a); printf("%s: USR1 %s\n", argv[1], a.sa_handler == SIG_DFL ? "as at first" : a.sa_handler == SIG_IGN ? "ignored" : "handled"); return 5; }
    signal(SIGUSR1, hit), signal(SIGUSR2, hit), signal(SIGCHLD, hit), pipe(p);
    // A plain child.
    pid = c3((struct list){.exit_signal = SIGCHLD}, 88); if (!pid) { printf("a child of %d\n", getppid() == 1), _exit(3); }
    waitpid(pid, &s, 0), printf("ended %d, told %d\n", WEXITSTATUS(s), got[SIGCHLD]);
    pid = c3((struct list){.exit_signal = SIGCHLD}, 64); if (!pid) _exit(4); waitpid(pid, &s, 0), printf("the short list %d\n", WEXITSTATUS(s));
    pid = c3((struct list){.exit_signal = SIGCHLD}, 120); if (!pid) _exit(5); waitpid(pid, &s, 0), printf("a longer list %d\n", WEXITSTATUS(s));
    // Numbers in both memories.
    int *n = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    pid = c3((struct list){.flags = CLONE_PARENT_SETTID | CLONE_CHILD_SETTID, .exit_signal = SIGCHLD, .parent_tid = (long)n, .child_tid = (long)(n + 1)}, 88); if (!pid) _exit(n[1] == getpid() ? 0 : 9); waitpid(pid, &s, 0), printf("numbers %d %d\n", n[0] == pid, WEXITSTATUS(s));
    // Without the handlers of its maker, but still ignoring what that ignored.
    signal(SIGUSR2, SIG_IGN); pid = c3((struct list){.flags = CLONE_CLEAR_SIGHAND, .exit_signal = SIGCHLD}, 88); if (!pid) { struct sigaction a, c; sigaction(SIGUSR1, 0, &a), sigaction(SIGUSR2, 0, &c); _exit((a.sa_handler == SIG_DFL) * 10 + (c.sa_handler == SIG_IGN)); } waitpid(pid, &s, 0), printf("handlers %d\n", WEXITSTATUS(s)); signal(SIGUSR2, hit);
    // A brother instead of a child.
    pid = fork(); if (!pid) { long q = c3((struct list){.flags = CLONE_PARENT}, 88); if (!q) { usleep(30000), printf("my parent is %d\n", getppid()), _exit(7); } say("not mine to wait for", waitpid(q, &s, 0)), write(p[1], &q, 8), _exit(0); }
    long q; read(p[0], &q, 8), waitpid(pid, 0, 0), say("but my parent's", waitpid(q, &s, 0) == q), printf("ended %d\n", WEXITSTATUS(s));
    // Another signal at the end, or none, and who may wait for such a child.
    got[SIGUSR1] = got[SIGCHLD] = 0; pid = old(SIGUSR1, 0, 0, 0); if (!pid) _exit(8); usleep(30000); printf("told USR1 %d, CHLD %d\n", got[SIGUSR1], got[SIGCHLD]), say("not seen", waitpid(pid, &s, 0)), say("seen with", waitpid(pid, &s, __WCLONE) == pid), printf("ended %d\n", WEXITSTATUS(s));
    pid = c3((struct list){0}, 88); if (!pid) _exit(9); usleep(30000), printf("told nothing %d %d\n", got[SIGUSR1], got[SIGCHLD]), say("any at all", waitpid(-1, &s, __WALL) == pid), printf("ended %d\n", WEXITSTATUS(s));
    pid = old(SIGUSR1, 0, 0, 0); if (!pid) { execl("/clone", "clone", "a new program", NULL); } usleep(100000), say("told as usual after execve", waitpid(pid, &s, 0) == pid), printf("ended %d\n", WEXITSTATUS(s));
    pid = fork(); if (!pid) _exit(1); say("only others", waitpid(pid, &s, __WCLONE)), waitpid(pid, &s, 0);
    // glibc and musl spawn programs their own way.
    posix_spawnattr_t at; posix_spawnattr_init(&at); sigset_t all; sigfillset(&all), posix_spawnattr_setsigdefault(&at, &all), posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGDEF); pid_t sp; char *av[] = {"clone", "spawned", 0}; int e = posix_spawn(&sp, "/clone", 0, &at, av, environ); waitpid(sp, &s, 0), printf("spawn %d\n", e), printf("ended %d\n", WEXITSTATUS(s));
    at_once();
    // What is refused.
    refused("too short", (struct list){.exit_signal = SIGCHLD}, 63), refused("too long", (struct list){.exit_signal = SIGCHLD}, 5000), refused("unknown wishes", (struct list){.exit_signal = SIGCHLD, .more = {1}}, 120), say("no list", syscall(435, 8, 88));
    refused("a flag nobody knows", (struct list){.flags = 1ul << 50, .exit_signal = SIGCHLD}, 88), refused("the signal among the flags", (struct list){.flags = SIGCHLD}, 88), refused("an old bit", (struct list){.flags = 0x400000}, 88), refused("a signal too high", (struct list){.exit_signal = 65}, 88);
    refused("a brother with a signal", (struct list){.flags = CLONE_PARENT, .exit_signal = SIGCHLD}, 88), refused("a stack without a size", (struct list){.exit_signal = SIGCHLD, .stack = (long)n}, 88), refused("a size without a stack", (struct list){.exit_signal = SIGCHLD, .stack_size = 99}, 88), refused("a thread alone", (struct list){.flags = CLONE_THREAD}, 88), refused("handlers both ways", (struct list){.flags = CLONE_CLEAR_SIGHAND | CLONE_SIGHAND | CLONE_VM}, 88);
    if (getpid() == 1) refused("a brother of the first", (struct list){.flags = CLONE_PARENT}, 88);
    killed_together();
    say("none left", waitpid(-1, &s, __WALL));
    puts("done"), tcdrain(1);
    return 0;
}
