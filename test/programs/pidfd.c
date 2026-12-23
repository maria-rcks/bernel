// Descriptors for processes, and waitid. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#define PIDFD 3
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static int of(int pid, int flags) { return syscall(434, pid, flags); }
static long to(int fd, int sig) { return syscall(424, fd, sig, 0, 0); }
static long wait_id(int what, int id, siginfo_t *i, int how) { struct rusage u; memset(i, 0x55, sizeof *i); return syscall(SYS_waitid, what, id, i, how, &u); }
static void told(const char *what, long r, siginfo_t *i, int pid) { int e = errno; printf("%s: %ld", what, r < 0 ? -1 : r); if (r < 0) printf(" %s\n", strerror(e)); else printf(", signal %d, code %d, the one %d, status %d, errno %d\n", i->si_signo, i->si_code, i->si_pid == pid, i->si_status, i->si_errno); }
static int seen(int fd, int ms) { struct pollfd p = {fd, POLLIN}; int r = poll(&p, 1, ms); return r <= 0 ? r : p.revents & POLLIN ? 1 : 2; }
static int kid(int how) { fflush(stdout); int p = fork(); if (!p) { if (how == 0) _exit(7); if (how == 1) pause(); if (how == 2) usleep(100000), _exit(9); } return p; }
static void *idle(void *a) { *(int *)a = syscall(SYS_gettid); pause(); return 0; }
struct list { uint64_t flags, pidfd, child_tid, parent_tid, exit_signal, stack, stack_size, tls, set_tid, set_tid_size, cgroup; };
int main(void) {
    siginfo_t i; int p, f, g, s; char c;
    // waitid.
    p = kid(0), told("ended", wait_id(P_PID, p, &i, WEXITED), &i, p), told("again", wait_id(P_PID, p, &i, WEXITED), &i, p);
    p = kid(0), told("only a look", wait_id(P_ALL, 0, &i, WEXITED | WNOWAIT), &i, p), told("and now for good", wait_id(P_ALL, 0, &i, WEXITED), &i, p), told("nobody left", wait_id(P_ALL, 0, &i, WEXITED), &i, 0);
    p = kid(1), told("not yet", wait_id(P_PID, p, &i, WEXITED | WNOHANG), &i, 0), kill(p, SIGSTOP), told("stopped", wait_id(P_PID, p, &i, WSTOPPED), &i, p), told("told once", wait_id(P_PID, p, &i, WSTOPPED | WNOHANG), &i, 0), kill(p, SIGCONT), told("goes on", wait_id(P_PID, p, &i, WCONTINUED), &i, p), kill(p, SIGKILL), told("not asked for", wait_id(P_PID, p, &i, WSTOPPED | WNOHANG), &i, 0), told("killed", wait_id(P_PID, p, &i, WEXITED), &i, p);
    p = kid(0), told("of the own group", wait_id(P_PGID, 0, &i, WEXITED), &i, p); fflush(stdout), p = fork(); if (!p) setpgid(0, 0), _exit(3); setpgid(p, p), told("of its group", wait_id(P_PGID, p, &i, WEXITED), &i, p);
    told("nothing asked for", wait_id(P_ALL, 0, &i, 0), &i, 0), told("unknown wishes", wait_id(P_ALL, 0, &i, WEXITED | 64), &i, 0), told("unknown kind", wait_id(9, 0, &i, WEXITED), &i, 0), told("number 0", wait_id(P_PID, 0, &i, WEXITED), &i, 0), told("negative", wait_id(P_PID, -4, &i, WEXITED), &i, 0);
    p = kid(0), say("no place to write", syscall(SYS_waitid, P_PID, p, 0, WEXITED, 0)), p = kid(0), usleep(20000), say("a bad place", syscall(SYS_waitid, P_PID, p, (void *)8, WEXITED, 0)), say("and it is gone", syscall(SYS_waitid, P_PID, p, 0, WEXITED | WNOHANG, 0));
    // Descriptors.
    p = kid(1), f = of(p, 0), say("open", f < 0 ? f : 0), printf("closes on exec %d, flags %x\n", fcntl(f, F_GETFD), fcntl(f, F_GETFL) & O_NONBLOCK), printf("ready %d\n", seen(f, 0)), say("read", read(f, &c, 1)), say("write", write(f, &c, 1)), say("signal 0", to(f, 0)), say("a bad signal", to(f, 99));
    int e = epoll_create1(0); struct epoll_event ev = {EPOLLIN}, got; epoll_ctl(e, EPOLL_CTL_ADD, f, &ev), printf("epoll %d\n", epoll_wait(e, &got, 1, 0)), say("kill", to(f, SIGTERM)), printf("ready %d, epoll %d\n", seen(f, 5000), epoll_wait(e, &got, 1, 5000)), say("signal to a zombie", to(f, 0)), g = of(p, 0), say("open a zombie", g < 0 ? g : 0), close(g);
    told("by descriptor", wait_id(PIDFD, f, &i, WEXITED), &i, p), printf("still ready %d\n", seen(f, 0)), say("signal", to(f, 0)), told("again", wait_id(PIDFD, f, &i, WEXITED), &i, p), say("open it now", of(p, 0)), close(f), close(e);
    p = kid(2), f = of(p, O_NONBLOCK), told("without waiting", wait_id(PIDFD, f, &i, WEXITED), &i, p), printf("ready %d\n", seen(f, 5000)), told("and then", wait_id(PIDFD, f, &i, WEXITED), &i, p), close(f);
    say("nobody", of(99999, 0)), say("0", of(0, 0)), say("-1", of(-1, 0)), say("unknown flags", of(getpid(), 1)), say("a signal by another file", to(1, 0)), say("no file", to(77, 0)), told("wait by another file", wait_id(PIDFD, 1, &i, WEXITED), &i, 0), f = of(getpid(), 0), told("not a child", wait_id(PIDFD, f, &i, WEXITED), &i, 0), signal(SIGUSR1, SIG_IGN), say("to itself", to(f, SIGUSR1)), close(f);
    pthread_t t; int tid = 0; pthread_create(&t, 0, idle, &tid); while (!*(volatile int *)&tid) usleep(1000); f = of(tid, 0), printf("a thread's number: %s\n", f >= 0 ? "open" : errno == EINVAL || errno == ENOENT ? "refused" : strerror(errno));
    // From clone.
    f = -1; struct list l = {.flags = CLONE_PIDFD, .pidfd = (long)&f, .exit_signal = SIGCHLD}; fflush(stdout), p = syscall(435, &l, 88); if (!p) _exit(5); printf("clone3 gave one %d, closes on exec %d\n", f > 2, fcntl(f, F_GETFD)), told("its child", wait_id(PIDFD, f, &i, WEXITED), &i, p), close(f);
    f = -1, fflush(stdout), p = syscall(SYS_clone, CLONE_PIDFD | SIGCHLD, 0, &f, 0, 0); if (!p) _exit(6); printf("clone gave one %d\n", f > 2), told("its child", wait_id(PIDFD, f, &i, WEXITED), &i, p), close(f);
    say("two places in one", syscall(SYS_clone, CLONE_PIDFD | CLONE_PARENT_SETTID | SIGCHLD, 0, &f, 0, 0));
    // Handed to somebody else, and outliving the process.
    p = kid(1), f = of(p, 0), fflush(stdout), g = fork(); if (!g) { printf("a brother sees %d", seen(f, 0)), fflush(stdout), to(f, SIGKILL), printf(", then %d\n", seen(f, 5000)), fflush(stdout), told("may not wait", wait_id(PIDFD, f, &i, WEXITED), &i, 0), fflush(stdout), _exit(0); } waitpid(g, &s, 0), waitpid(p, &s, 0), printf("ended by %d\n", WTERMSIG(s)); for (int k = 0; k < 300; k++) { int q = fork(); if (!q) _exit(0); waitpid(q, 0, 0); } say("the number again, not the process", to(f, 0)), close(f);
    puts("done"), tcdrain(1);
    return 0;
}
