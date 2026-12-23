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
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    int s, p[2]; long pid; char b[16]; extern char **environ;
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
    // What is refused.
    refused("too short", (struct list){.exit_signal = SIGCHLD}, 63), refused("too long", (struct list){.exit_signal = SIGCHLD}, 5000), refused("unknown wishes", (struct list){.exit_signal = SIGCHLD, .more = {1}}, 120), say("no list", syscall(435, 8, 88));
    refused("a flag nobody knows", (struct list){.flags = 1ul << 50, .exit_signal = SIGCHLD}, 88), refused("the signal among the flags", (struct list){.flags = SIGCHLD}, 88), refused("an old bit", (struct list){.flags = 0x400000}, 88), refused("a signal too high", (struct list){.exit_signal = 65}, 88);
    refused("a brother with a signal", (struct list){.flags = CLONE_PARENT, .exit_signal = SIGCHLD}, 88), refused("a stack without a size", (struct list){.exit_signal = SIGCHLD, .stack = (long)n}, 88), refused("a size without a stack", (struct list){.exit_signal = SIGCHLD, .stack_size = 99}, 88), refused("a thread alone", (struct list){.flags = CLONE_THREAD}, 88), refused("handlers both ways", (struct list){.flags = CLONE_CLEAR_SIGHAND | CLONE_SIGHAND | CLONE_VM}, 88);
    if (getpid() == 1) refused("a brother of the first", (struct list){.flags = CLONE_PARENT}, 88);
    say("none left", waitpid(-1, &s, __WALL));
    puts("done"), tcdrain(1);
    return 0;
}
