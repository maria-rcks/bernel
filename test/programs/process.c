// Processes, signals and memory across fork, printed so that the output can be compared with Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static volatile int got, code, nested;
static void on(int s) { got = got * 100 + s; }
static void info(int s, siginfo_t *i, void *u) { got = s, code = i->si_code; }
static void nest(int s) { if (s == SIGUSR1) { raise(SIGUSR2); nested = nested * 10 + 1; } else nested = nested * 10 + 2; }
static sigjmp_buf back;
static void *volatile where;
static void fault(int s, siginfo_t *i, void *u) { where = i->si_addr, code = i->si_code; siglongjmp(back, s); }
static int data = 1;
static int reap(int pid) { int st = -1; if (waitpid(pid, &st, 0) != pid) perror("waitpid"); return st; }
static void set(int s, void (*h)(int), int flags) { struct sigaction a = {0}; a.sa_handler = h, a.sa_flags = flags; sigaction(s, &a, 0); }
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IONBF, 0);
    if (argc > 1 && !strcmp(argv[1], "again")) {
        printf("again with %d arguments, last %s, X is %s, inherited %d, closed %d, ignored %d\n", argc, argv[argc - 1], getenv("X"),
            fcntl(20, F_GETFD), fcntl(21, F_GETFD), signal(SIGHUP, SIG_DFL) == SIG_IGN);
        return 7;
    }
    int st, pid, p[2];
    char *own = mmap(0, 8192, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), *both = mmap(0, 8192, 3, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    own[0] = both[0] = 1;
    if (!(pid = fork())) { data = 2, own[0] = 2, both[0] = 2, both[4096] = 3; _exit(data * 10 + own[0]); }
    say("child says", WEXITSTATUS(reap(pid)));
    printf("parent keeps %d %d, shares %d %d\n", data, own[0], both[0], both[4096]);
    say("no more children", wait(&st));
    if (!(pid = fork())) for (;;) pause();
    say("not yet", waitpid(pid, &st, WNOHANG));
    kill(pid, SIGTERM);
    printf("killed by %d\n", WTERMSIG(reap(pid)));
    if (!(pid = fork())) *(volatile int *)8 = 1;
    printf("fault ends it with %d\n", WTERMSIG(reap(pid)));
    say("kill nobody", kill(30000, 0));
    say("kill badly", kill(getpid(), 99));

    pipe(p);
    if (!(pid = fork())) { close(p[0]); write(p[1], "from the child", 14); _exit(0); }
    close(p[1]);
    char b[64] = {0};
    long n = 0, k;
    while ((k = read(p[0], b + n, 63 - n)) > 0) n += k;
    printf("pipe: %s\n", b), reap(pid);
    close(p[0]);
    pipe(p), close(p[0]);
    if (!(pid = fork())) { write(p[1], "x", 1); _exit(1); }
    printf("broken pipe ends it with %d\n", WTERMSIG(reap(pid)));
    signal(SIGPIPE, SIG_IGN);
    say("or fails", write(p[1], "x", 1));

    set(SIGUSR1, on, 0), got = 0;
    raise(SIGUSR1);
    printf("handler ran for %d\n", got);
    sigset_t m, o;
    sigemptyset(&m), sigaddset(&m, SIGUSR1);
    sigprocmask(SIG_BLOCK, &m, 0), got = 0;
    raise(SIGUSR1);
    sigpending(&o);
    printf("blocked: ran %d, pending %d\n", got, sigismember(&o, SIGUSR1));
    sigemptyset(&o);
    say("suspend", sigsuspend(&o));
    printf("then ran %d\n", got);
    sigprocmask(SIG_SETMASK, 0, &o);
    printf("mask is back %d\n", sigismember(&o, SIGUSR1));
    sigprocmask(SIG_UNBLOCK, &m, 0);
    struct sigaction a = {0};
    a.sa_sigaction = info, a.sa_flags = SA_SIGINFO;
    sigaction(SIGUSR1, &a, 0), kill(getpid(), SIGUSR1);
    printf("info %d %d\n", got, code);
    set(SIGUSR1, nest, 0), set(SIGUSR2, nest, 0);
    raise(SIGUSR1);
    printf("nested %d\n", nested);
    set(SIGUSR1, on, SA_RESETHAND);
    raise(SIGUSR1), sigaction(SIGUSR1, 0, &a);
    printf("reset %d\n", a.sa_handler == SIG_DFL);
    a.sa_sigaction = fault, a.sa_flags = SA_SIGINFO, sigaction(SIGSEGV, &a, 0);
    if (!(st = sigsetjmp(back, 1))) *(volatile int *)0x1230 = 1;
    printf("caught %d at %p code %d\n", st, where, code);
    if (!(st = sigsetjmp(back, 1))) *(volatile int *)main = 1;
    printf("caught %d, code %d\n", st, code);
    signal(SIGSEGV, SIG_DFL);
    // Vector registers survive a handler and a switch.
    double x = 1.5;
    set(SIGUSR1, on, 0);
    for (int i = 0; i < 100; i++) { x = x * 1.01; if (i == 50) raise(SIGUSR1), usleep(1000); }
    printf("floats %.6f\n", x);

    // A read that a signal interrupts: goes on with SA_RESTART, fails without.
    for (int again = 0; again < 2; again++) {
        set(SIGUSR1, on, again ? SA_RESTART : 0), pipe(p), got = 0;
        int me = getpid();
        if (!(pid = fork())) { usleep(20000), kill(me, SIGUSR1), usleep(20000), write(p[1], "late", 4); _exit(0); }
        memset(b, 0, 64), n = read(p[0], b, 63);
        say(again ? "read with restart" : "read without", n);
        printf("%s, handler ran %d\n", b, got), reap(pid), close(p[0]), close(p[1]);
    }
    struct timespec t = {5, 0}, left;
    int me = getpid();
    if (!(pid = fork())) { usleep(20000), kill(me, SIGUSR1); _exit(0); }
    say("sleep cut short", nanosleep(&t, &left));
    printf("left %ld\n", (long)left.tv_sec), reap(pid);
    set(SIGCHLD, on, 0), got = 0;
    if (!(pid = fork())) _exit(3);
    while (!got) usleep(1000);
    printf("told of child: %d, status %d\n", got, WEXITSTATUS(reap(pid)));
    signal(SIGCHLD, SIG_IGN);
    if (!(pid = fork())) _exit(3);
    say("nobody to wait for", waitpid(pid, &st, 0));
    signal(SIGCHLD, SIG_DFL);

    if (!(pid = fork())) for (;;) pause();
    kill(pid, SIGSTOP);
    waitpid(pid, &st, WUNTRACED);
    printf("stopped %d by %d\n", WIFSTOPPED(st), WSTOPSIG(st));
    kill(pid, SIGCONT);
    waitpid(pid, &st, WCONTINUED);
    printf("goes on %d\n", WIFCONTINUED(st));
    kill(pid, SIGKILL), printf("ends by %d\n", WTERMSIG(reap(pid)));
    if (!(pid = fork())) { say("new session", setsid() == getpid()); say("twice", setsid()); _exit(getpgrp() == getpid()); }
    printf("leads its group %d\n", WEXITSTATUS(reap(pid)));

    signal(SIGHUP, SIG_IGN), set(SIGUSR1, on, 0);
    dup2(1, 20), dup3(1, 21, O_CLOEXEC);
    if (!(pid = fork())) { char *env[] = {"X=yes", 0}; execle(argv[0], "me", "again", "", "last one", (char *)0, env); _exit(1); }
    printf("exec ended with %d\n", WEXITSTATUS(reap(pid)));
    if (!(pid = vfork())) { execl("/nothing", "x", (char *)0); _exit(errno); }
    printf("exec of nothing: %d\n", WEXITSTATUS(reap(pid)));
    if (!(pid = fork())) { if (!fork()) { usleep(30000); _exit(0); } _exit(0); }
    reap(pid);
    if (getpid() == 1) say("orphan comes to the first", wait(0) > 0);
    tcdrain(1);
    return 0;
}
