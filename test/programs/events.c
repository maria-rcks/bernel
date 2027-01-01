// epoll and the files made for it, timers, and signals that are read. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/timerfd.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static int ep;
static int watch(int op, int fd, unsigned ev, long tag) { struct epoll_event e = {ev, {.u64 = tag}}; return epoll_ctl(ep, op, fd, &e); }
static void look(const char *what, int max, int wait) {
    struct epoll_event e[64];
    int n = epoll_wait(ep, e, max, wait);
    printf("%s: %d", what, n);
    if (n < 0) printf(" %s", strerror(errno));
    for (int i = 0; i < n; i++) printf(" [%ld %x]", (long)e[i].data.u64, e[i].events);
    puts("");
}
static volatile int got[65];
static void hit(int s) { got[s]++; }
static uint64_t number(int fd) { uint64_t n = 0; return read(fd, &n, 8) == 8 ? n : -(uint64_t)errno; }
static long total; static int shared_ep, stop_pipe[2], feed[2];
static void *worker(void *a) {
    for (;;) {
        struct epoll_event e; char b[8];
        if (epoll_wait(shared_ep, &e, 1, -1) != 1) continue;
        if (e.data.fd == stop_pipe[0]) return 0;
        long n = read(e.data.fd, b, 8);
        if (n > 0) __atomic_add_fetch(&total, n, __ATOMIC_SEQ_CST);
    }
}

int main(void) {
    setvbuf(stdout, 0, _IOLBF, 0);
    int a[2], b[2]; char room[70000];
    pipe2(a, O_NONBLOCK), pipe2(b, O_NONBLOCK);
    ep = epoll_create1(EPOLL_CLOEXEC);
    printf("closes on exec: %d\n", fcntl(ep, F_GETFD));
    struct stat st; fstat(ep, &st), printf("mode %o\n", st.st_mode);
    say("flags", epoll_create1(5)), say("size 0", epoll_create(0));
    say("add", watch(EPOLL_CTL_ADD, a[0], EPOLLIN, 1)), say("again", watch(EPOLL_CTL_ADD, a[0], EPOLLIN, 1));
    say("writer", watch(EPOLL_CTL_ADD, a[1], EPOLLOUT, 2));
    say("change what isn't there", watch(EPOLL_CTL_MOD, b[0], EPOLLIN, 1)), say("remove it", watch(EPOLL_CTL_DEL, b[0], 0, 1));
    say("a file", watch(EPOLL_CTL_ADD, open("/x", O_RDWR | O_CREAT, 0600), EPOLLIN, 1)), say("a folder", watch(EPOLL_CTL_ADD, open("/", O_RDONLY), EPOLLIN, 1));
    say("itself", watch(EPOLL_CTL_ADD, ep, EPOLLIN, 1)), say("nothing", watch(EPOLL_CTL_ADD, 99, EPOLLIN, 1)), say("strange", watch(9, a[0], 0, 1));
    { struct epoll_event e; say("not an epoll", epoll_wait(a[0], &e, 1, 0)), say("no room", epoll_wait(ep, &e, 0, 0)), say("bad address", epoll_wait(ep, (void *)8, 1, 0)); }

    look("writer is ready", 8, 0), look("still", 8, 0);
    write(a[1], "abc", 3), look("both", 8, 0);
    look("one at a time", 1, 0), look("the other", 1, 0);
    read(a[0], room, 9), look("read", 8, 0);
    watch(EPOLL_CTL_MOD, a[1], 0, 2), look("asks for nothing", 8, 0);
    watch(EPOLL_CTL_MOD, a[0], EPOLLIN | EPOLLET, 3);
    write(a[1], "x", 1), look("edge", 8, 0), look("only once", 8, 0), write(a[1], "y", 1), look("again with news", 8, 0);
    watch(EPOLL_CTL_MOD, a[0], EPOLLIN | EPOLLET, 4), look("changing counts as news", 8, 0), look("once", 8, 0);
    watch(EPOLL_CTL_MOD, a[0], EPOLLIN | EPOLLONESHOT, 5), look("one time", 8, 0), write(a[1], "z", 1), look("over", 8, 0);
    watch(EPOLL_CTL_MOD, a[0], EPOLLIN | EPOLLONESHOT, 6), look("armed again", 8, 0);
    watch(EPOLL_CTL_MOD, a[0], EPOLLIN, 7), read(a[0], room, 9);
    // A copy keeps a watched file open.
    int copy = dup(a[0]);
    say("the copy is another", watch(EPOLL_CTL_ADD, copy, EPOLLIN, 8));
    write(a[1], "x", 1), look("both know", 8, 0), read(a[0], room, 9);
    close(a[0]), write(a[1], "x", 1), look("closed, but the copy is open", 8, 0);
    close(copy), look("now it is gone", 8, 0);
    watch(EPOLL_CTL_MOD, a[1], 0, 2), look("nobody reads", 8, 0);
    close(a[1]);
    watch(EPOLL_CTL_ADD, b[0], EPOLLIN, 9), close(b[1]), look("nobody writes", 8, 0), watch(EPOLL_CTL_DEL, b[0], 0, 0), look("removed", 8, 0);

    // Waiting.
    pipe2(a, O_NONBLOCK), watch(EPOLL_CTL_ADD, a[0], EPOLLIN, 10);
    long t = ms(); look("a while", 8, 60), t = ms() - t, printf("in time: %d\n", t >= 58 && t < 3000);
    if (!fork()) { usleep(30000), write(a[1], "x", 1), _exit(0); }
    look("someone else writes", 8, 5000), wait(0), read(a[0], room, 9);
    // One epoll file watches another.
    int inner = ep; ep = epoll_create1(0);
    say("nest", watch(EPOLL_CTL_ADD, inner, EPOLLIN, 11)), look("quiet", 8, 0), write(a[1], "x", 1), look("through two", 8, 0);
    struct pollfd p = {ep, POLLIN | POLLOUT, 0}; printf("poll %d %x\n", poll(&p, 1, 0), p.revents);
    int outer = ep; ep = inner; say("a loop", watch(EPOLL_CTL_ADD, outer, EPOLLIN, 1)), ep = outer;
    read(a[0], room, 9), look("quiet again", 8, 0);
    { int chain[8]; chain[0] = epoll_create1(0); int i; for (i = 1; i < 8; i++) { chain[i] = ep = epoll_create1(0); if (watch(EPOLL_CTL_ADD, chain[i - 1], EPOLLIN, i)) break; } printf("nested %d deep %s\n", i, strerror(errno)); }
    close(inner), ep = outer, look("the inner one closed", 8, 0);

    // Many at once, and many who wait.
    int many[100][2]; ep = epoll_create1(0);
    for (int i = 0; i < 100; i++) pipe(many[i]), watch(EPOLL_CTL_ADD, many[i][0], EPOLLIN, i);
    for (int i = 0; i < 100; i += 7) write(many[i][1], "x", 1);
    { struct epoll_event e[64]; int n = epoll_wait(ep, e, 64, 0), sum = 0; for (int i = 0; i < n; i++) sum += e[i].data.u64; printf("many: %d %d\n", n, sum); }
    { struct epoll_event e[4]; char seen[100] = {0}; int all = 0; for (int i = 0; i < 4; i++) { int n = epoll_wait(ep, e, 4, 0); for (int k = 0; k < n; k++) if (!seen[e[k].data.u64]++) all++; } printf("in turns: %d\n", all); }
    for (int i = 0; i < 100; i++) close(many[i][0]), close(many[i][1]);
    look("all closed", 8, 0);
    pipe2(feed, O_NONBLOCK), pipe(stop_pipe), shared_ep = epoll_create1(0);
    { struct epoll_event e = {EPOLLIN, {.fd = feed[0]}}; epoll_ctl(shared_ep, EPOLL_CTL_ADD, feed[0], &e); e.data.fd = stop_pipe[0], epoll_ctl(shared_ep, EPOLL_CTL_ADD, stop_pipe[0], &e); }
    pthread_t w[4]; for (int i = 0; i < 4; i++) pthread_create(&w[i], 0, worker, 0);
    long sent = 0; while (sent < 200000) { long n = write(feed[1], room, 100); if (n > 0) sent += n; }
    while (__atomic_load_n(&total, __ATOMIC_SEQ_CST) < sent) usleep(1000);
    write(stop_pipe[1], "x", 1); for (int i = 0; i < 4; i++) pthread_join(w[i], 0);
    printf("four threads read %ld of %ld\n", total, sent);

    // eventfd
    int e1 = eventfd(3, EFD_NONBLOCK), e2 = eventfd(3, EFD_NONBLOCK | EFD_SEMAPHORE);
    printf("count %ld %ld\n", (long)number(e1), (long)number(e1));
    printf("one by one %ld %ld %ld %ld\n", (long)number(e2), (long)number(e2), (long)number(e2), (long)number(e2));
    uint64_t n = -2; say("nearly full", write(e1, &n, 8)); n = 1; say("too much", write(e1, &n, 8)); n = -1; say("never", write(e1, &n, 8));
    p = (struct pollfd){e1, POLLIN | POLLOUT, 0}, poll(&p, 1, 0), printf("poll %x\n", p.revents);
    say("short read", read(e1, room, 4)), say("long read", read(e1, room, 16)), n = 5, say("long write", write(e1, &n, 8)), printf("%ld\n", (long)number(e1));
    ep = epoll_create1(0), watch(EPOLL_CTL_ADD, e1, EPOLLIN | EPOLLET, 1), look("empty", 8, 0), n = 1, write(e1, &n, 8), look("one", 8, 0), write(e1, &n, 8), look("two", 8, 0), printf("%ld\n", (long)number(e1));
    int off = 0; ioctl(e1, FIONBIO, &off); if (!fork()) { usleep(30000), n = 7, write(e1, &n, 8), _exit(0); } printf("waited for %ld\n", (long)number(e1)), wait(0);

    // timerfd
    int tf = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK); struct itimerspec i = {{0, 20000000}, {0, 30000000}}, o;
    printf("not set %ld\n", (long)number(tf)), say("set", timerfd_settime(tf, 0, &i, 0));
    watch(EPOLL_CTL_ADD, tf, EPOLLIN, 2), t = ms(), look("over", 8, 1000), t = ms() - t, printf("in time: %d, %ld\n", t >= 28 && t < 3000, (long)(number(tf) >= 1));
    usleep(75000); n = number(tf), printf("several: %d\n", n >= 3), timerfd_gettime(tf, &o), printf("every %ld, left %d\n", o.it_interval.tv_nsec, o.it_value.tv_nsec > 0 && o.it_value.tv_nsec <= 20000000);
    memset(&i, 0, sizeof i), timerfd_settime(tf, 0, &i, &o), printf("was every %ld\n", o.it_interval.tv_nsec), usleep(30000), printf("stopped %ld\n", (long)number(tf)), look("quiet", 8, 0);
    i.it_value.tv_sec = 0, i.it_value.tv_nsec = 1, timerfd_settime(tf, TFD_TIMER_ABSTIME, &i, 0), usleep(10000), printf("long over %ld\n", (long)number(tf));
    int wall = timerfd_create(CLOCK_REALTIME, 0); clock_gettime(CLOCK_REALTIME, &i.it_value), i.it_value.tv_nsec += 40000000; if (i.it_value.tv_nsec >= 1000000000) i.it_value.tv_nsec -= 1000000000, i.it_value.tv_sec++;
    t = ms(), timerfd_settime(wall, TFD_TIMER_ABSTIME, &i, 0), printf("time of day %ld", (long)number(wall)), t = ms() - t, printf(", in time: %d\n", t >= 35 && t < 3000);
    say("a clock that isn't", timerfd_create(77, 0));

    // Signals to read.
    sigset_t set, none; sigemptyset(&set), sigemptyset(&none), sigaddset(&set, SIGUSR1), sigaddset(&set, SIGUSR2), sigaddset(&set, SIGCHLD), sigprocmask(SIG_BLOCK, &set, 0);
    int sf = signalfd(-1, &set, SFD_NONBLOCK | SFD_CLOEXEC); struct signalfd_siginfo s[3];
    say("none", read(sf, s, sizeof s)), kill(getpid(), SIGUSR2), kill(getpid(), SIGUSR1), kill(getpid(), SIGUSR1);
    watch(EPOLL_CTL_ADD, sf, EPOLLIN, 3), look("signals", 8, 0);
    long r = read(sf, s, sizeof s); printf("read %ld: %d %d, from me %d, code %d\n", r, s[0].ssi_signo, s[1].ssi_signo, s[0].ssi_pid == getpid(), s[0].ssi_code);
    int pid = fork(); if (!pid) _exit(9);
    look("a child", 8, 1000), read(sf, s, sizeof s), printf("%d: status %d, code %d, it %d\n", s[0].ssi_signo, s[0].ssi_status, s[0].ssi_code, s[0].ssi_pid == pid), wait(0);
    look("quiet", 8, 0), say("short", read(sf, s, 100));
    siginfo_t info; struct timespec soon = {0, 30000000}, now0 = {0, 0};
    t = ms(), say("no signal comes", sigtimedwait(&set, &info, &soon)), t = ms() - t, printf("in time: %d\n", t >= 28 && t < 3000), say("at once", sigtimedwait(&set, &info, &now0));
    kill(getpid(), SIGUSR1), say("there already", sigtimedwait(&set, &info, 0)), printf("%d %d %d\n", info.si_signo, info.si_code, info.si_pid == getpid());
    pid = fork(); if (!pid) { usleep(20000), kill(getppid(), SIGUSR2), usleep(20000), _exit(3); }
    say("comes", sigwaitinfo(&set, &info)), say("and the end", sigwaitinfo(&set, &info)), printf("%d %d %d\n", info.si_code, info.si_status, info.si_pid == pid), wait(0);
    struct sigaction sa = {.sa_handler = hit}; sigaction(SIGALRM, &sa, 0), sigaction(SIGUSR1, &sa, 0), sigaction(SIGTERM, &sa, 0);
    // The mask for one call.
    kill(getpid(), SIGUSR1); { struct epoll_event e; say("let in for the call", epoll_pwait(ep, &e, 1, 1000, &none)); } printf("USR1 %d\n", got[SIGUSR1]);
    // Alarms.
    struct itimerval it = {{0, 0}, {0, 30000}}, was; t = ms(), setitimer(ITIMER_REAL, &it, 0), pause(), t = ms() - t, printf("ALRM %d, in time: %d\n", got[SIGALRM], t >= 28 && t < 3000);
    it.it_interval.tv_usec = 10000, setitimer(ITIMER_REAL, &it, 0); while (got[SIGALRM] < 4) pause();
    memset(&it, 0, sizeof it), setitimer(ITIMER_REAL, &it, &was), printf("was every %ld\n", was.it_interval.tv_usec), got[SIGALRM] = 0, usleep(30000), printf("stopped %d\n", got[SIGALRM]);
    say("alarm", alarm(100)), say("again", alarm(0)), say("none", alarm(0));
    alarm(1), pid = fork(); if (!pid) _exit(alarm(0)); waitpid(pid, &off, 0), printf("a child has none: %d\n", WEXITSTATUS(off)), alarm(0);

    // Orphans, and what a parent leaves behind.
    prctl(PR_SET_CHILD_SUBREAPER, 1), prctl(PR_GET_CHILD_SUBREAPER, &off), printf("takes orphans in: %d\n", off);
    pid = fork(); if (!pid) { if (!fork()) { usleep(30000), _exit(getppid() == 1 ? 1 : 2); } _exit(0); }
    waitpid(pid, 0, 0), pid = wait(&off), printf("an orphan came: %d, status %d\n", pid > 0, WEXITSTATUS(off));
    int tell[2]; pipe(tell); pid = fork();
    if (!pid) { if (!fork()) { prctl(PR_SET_PDEATHSIG, SIGTERM), write(tell[1], "x", 1); while (!got[SIGTERM]) usleep(1000); printf("the parent ended: %d\n", got[SIGTERM]), _exit(0); } read(tell[0], room, 1), _exit(0); }
    waitpid(pid, 0, 0), wait(0);
    char name[17] = {0}; prctl(PR_SET_NAME, "a name that is too long"), prctl(PR_GET_NAME, name), puts(name);
    printf("new rights %d", prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0)), prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0), printf(" %d\n", prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0)), say("no such thing", prctl(12345, 0, 0, 0, 0));
    struct utsname u; sethostname("a-machine", 9), setdomainname("a-domain", 8), uname(&u), printf("%s %s\n", u.nodename, u.domainname), say("too long", sethostname(room, 65));
    puts("done"), tcdrain(1);
    return 0;
}
