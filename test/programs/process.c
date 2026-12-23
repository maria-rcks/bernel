// Processes, signals and memory across fork, printed so that the output can be compared with Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <setjmp.h>
#include <sys/auxv.h>
#include <sys/personality.h>
#include <sys/uio.h>
#include <sys/mman.h>
#include <sys/epoll.h>
#include <sys/select.h>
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
// Whoever waits, is stopped and goes on, waits on as if nothing had been. A handler ends the same calls.
static void beep(int sig) {}
static long waits(int how) {
    struct timespec t = {0, 300000000}, none = {5}; struct timeval v = {0, 300000}; sigset_t set; sigemptyset(&set); struct epoll_event ev; struct pollfd p = {-1};
    if (how == 0) return pause(); if (how == 1) return poll(&p, 1, 300); if (how == 2) return select(0, 0, 0, 0, &v); if (how == 3) return nanosleep(&t, 0); if (how == 4) return ppoll(&p, 1, &t, &set); if (how == 5) return sigsuspend(&set); if (how == 6) return epoll_wait(epoll_create1(0), &ev, 1, 300);
    return pselect(0, 0, 0, 0, &t, &set);
}
static void stopped(void) {
    const char *name[] = {"pause", "poll", "select", "nanosleep", "ppoll", "sigsuspend", "epoll_wait", "pselect"}; int st;
    for (int how = 0; how < 8; how++) for (int hit = 0; hit < 2; hit++) {
        int pid = fork(); if (!pid) { signal(SIGUSR1, beep), signal(SIGALRM, beep); struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); if (!hit && (how == 0 || how == 5)) ualarm(300000, 0); long r = waits(how); int e = errno; clock_gettime(CLOCK_MONOTONIC, &b); long ms = (b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000; printf("%s, %s: %ld %s, %s\n", name[how], hit ? "a handler" : "stopped", r, r < 0 ? strerror(e) : "", ms < 290 ? "early" : ms < 400 ? "in time" : "late"); fflush(stdout), _exit(0); }
        usleep(60000); if (hit) kill(pid, SIGUSR1); else { kill(pid, SIGSTOP), waitpid(pid, &st, WUNTRACED), usleep(50000), kill(pid, SIGCONT); } waitpid(pid, &st, 0);
    }
}
static int heard, its_code; static long word; static void hears(int s, siginfo_t *i, void *u) { heard++, its_code = i->si_code, word = (long)i->si_value.sival_ptr; }
static void others(void) { // Another process's memory, signals with a word along, and what a personality is.
    char *a = mmap(0, 12288, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), b[9000], c[9000]; int s, i, bad = 0, go[2]; for (i = 0; i < 12288; i++) a[i] = i * 7; mprotect(a + 8192, 4096, PROT_READ), pipe(go);
    fflush(stdout); int pid = fork(); if (!pid) { char x; read(go[0], &x, 1); int changed = 0; for (int k = 0; k < 8192; k++) changed += a[k] != (char)(k * 7); printf("changed for the child: %d, %d\n", changed, a[100] == 'z'); fflush(stdout), _exit(0); }
    struct iovec l[2] = {{b, 5000}, {c, 100}}, r[2] = {{a + 10, 3000}, {a + 6000, 2100}}; memset(b, 0, 9000), memset(c, 0, 9000);
    say("read", process_vm_readv(pid, l, 2, r, 2, 0)); for (i = 0; i < 3000; i++) bad += b[i] != (char)((i + 10) * 7); for (i = 3000; i < 5000; i++) bad += b[i] != (char)((i + 3000) * 7); for (i = 0; i < 100; i++) bad += c[i] != (char)((i + 8000) * 7); printf("wrong %d\n", bad);
    memset(b, 'z', 9000), l[0] = (struct iovec){b, 50}, r[0] = (struct iovec){a + 90, 50}; say("write", process_vm_writev(pid, l, 1, r, 1, 0)), printf("ours is as it was %d\n", a[100] == (char)700); l[0].iov_len = 10, r[0] = (struct iovec){a + 8192, 10}; say("where it may not", process_vm_writev(pid, l, 1, r, 1, 0)), r[0].iov_base = (void *)4096, say("where nothing is", process_vm_readv(pid, l, 1, r, 1, 0)), say("flags", process_vm_readv(pid, l, 1, r, 1, 1)), say("nobody", process_vm_readv(99999, l, 1, r, 1, 0));
    r[0].iov_base = a; int q; if (!(q = fork())) { setuid(1000), say("another's", process_vm_readv(pid, l, 1, r, 1, 0)), fflush(stdout), _exit(0); } waitpid(q, &s, 0), write(go[1], "x", 1), waitpid(pid, &s, 0), close(go[0]), close(go[1]), munmap(a, 12288);
    struct sigaction h = {.sa_sigaction = hears, .sa_flags = SA_SIGINFO}, was; sigaction(SIGUSR1, &h, &was); say("with a word", sigqueue(getpid(), SIGUSR1, (union sigval){.sival_ptr = (void *)0x123456789abcl})), printf("told %d, code %d, word %lx\n", heard, its_code, word);
    siginfo_t n = {.si_signo = SIGUSR1, .si_code = -7}; n.si_value.sival_int = 5; say("to a thread", syscall(SYS_rt_tgsigqueueinfo, getpid(), getpid(), SIGUSR1, &n)), printf("told %d, code %d, word %d\n", heard, its_code, (int)word), say("asks only", sigqueue(getpid(), 0, (union sigval){0})), say("nobody", sigqueue(99999, SIGUSR1, (union sigval){0}));
    if (!(q = fork())) { n.si_code = SI_USER, say("a lie", syscall(SYS_rt_sigqueueinfo, getppid(), SIGUSR1, &n)), n.si_code = SI_TKILL, say("another", syscall(SYS_rt_sigqueueinfo, getppid(), SIGUSR1, &n)), fflush(stdout), _exit(0); } waitpid(q, &s, 0), sigaction(SIGUSR1, &was, 0);
    say("personality", personality(0xffffffff)), say("no random places", personality(ADDR_NO_RANDOMIZE)), say("now", personality(0xffffffff)); if (!(q = fork())) { say("a child's", personality(0xffffffff)), fflush(stdout), _exit(0); } waitpid(q, &s, 0), say("back", personality(0)); struct timespec t = {9, 0}; say("its turn", syscall(SYS_sched_rr_get_interval, 0, &t)), printf("%d\n", t.tv_sec == 0);
}
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "path")) { printf("%s was started by %s\n", argv[0], (char *)getauxval(AT_EXECFN)); return 0; }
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

    // A program learns the path it was started by, whatever its first argument says.
    chdir("/"), symlink("/process", "/a-link"); int script = open("/a-script", O_CREAT | O_WRONLY, 0755); write(script, "#!/process path\n", 16), close(script);
    const char *paths[] = {"/process", "process", "./process", "//process", "/a-link", "/a-script", "a-script"}; for (int i = 0; i < 7; i++) { fflush(stdout); if (!(pid = fork())) { execl(paths[i], "other", "path", "x", (char *)0), _exit(1); } printf("ended with %d\n", WEXITSTATUS(reap(pid))); }
    fflush(stdout); if (!(pid = fork())) { putenv("PATH=/nowhere:/"), execlp("process", "by name", "path", (char *)0), _exit(1); } reap(pid), unlink("/a-link"), unlink("/a-script");
    others(), fflush(stdout), stopped();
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
