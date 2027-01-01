// Limits: what is set can be read back, and what is limited stops there. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static void set(int what, long soft, long hard) { struct rlimit l = {soft, hard}; if (setrlimit(what, &l)) say("set", -1); }
static volatile int got;
static void hit(int s) { got++; }
static int deep(int n) { volatile char b[4096]; b[0] = n; return n ? deep(n - 1) + b[0] : 0; }
static void ended(int p) { int s; waitpid(p, &s, 0); if (WIFSIGNALED(s)) printf("ended by %d\n", WTERMSIG(s)); else if (s) printf("ended with %d\n", WEXITSTATUS(s)); }
#define IN(...) ended(({ int p_ = fork(); if (!p_) { __VA_ARGS__; _exit(0); } p_; }))
static int listed(void) { mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0); DIR *d = opendir("/proc/self/fd"); int n = 0; struct dirent *e; while (d && (e = readdir(d))) n += e->d_name[0] != '.'; if (d) closedir(d); return n - 1; }
static void many(void) { // More descriptors than fit into one page of them.
    struct rlimit l; getrlimit(RLIMIT_NOFILE, &l), printf("at first %ld %ld\n", (long)l.rlim_cur, (long)l.rlim_max), say("more than there can be", setrlimit(RLIMIT_NOFILE, &(struct rlimit){1048577, 1048577})), set(RLIMIT_NOFILE, 1048576, 1048576);
    int p[2], bad = 0, before = listed(), st; pipe(p); for (int i = p[1] + 1; i < 3000; i++) bad += dup(p[0]) != i; printf("one after another, wrong %d, listed %d\n", bad, listed() - before);
    say("a hole", (close(1500), close(700), dup(p[0]))), say("the next", dup(p[0])), say("then", dup(p[0])), say("from 600", fcntl(p[0], F_DUPFD, 600)), say("from 4000", fcntl(p[0], F_DUPFD_CLOEXEC, 4000)), say("far", dup2(p[0], 600000)), say("the last", dup2(p[0], 1048575)), say("past it", dup2(p[0], 1048576)), say("nothing there", fcntl(5000, F_GETFD)), say("nor there", fcntl(900000, F_GETFD)), say("closed twice", (close(600000), close(600000)));
    fcntl(2000, F_SETFD, 1), printf("marked %d %d %d\n", fcntl(2000, F_GETFD), fcntl(2001, F_GETFD), fcntl(4000, F_GETFD));
    struct pollfd w = {2500, POLLIN}; say("poll", poll(&w, 1, 0)), write(p[1], "x", 1), say("poll", poll(&w, 1, 0)); unsigned long *s = calloc(1, 1 << 17); s[2900 / 64] = 1ul << 2900 % 64; struct timeval t = {0, 0}; say("select", syscall(SYS_select, 2901, s, 0, 0, &t)), printf("%d\n", s[2900 / 64] == 1ul << 2900 % 64);
    if (!fork()) { char c = 0; printf("a child reads %ld", (long)read(1048575, &c, 1)), printf(" %c, listed %d\n", c, listed() - before), dup2(p[0], 9999), exit(0); } wait(&st), say("not in the parent", fcntl(9999, F_GETFD));
    fflush(stdout); if (!fork()) execl("/proc/self/exe", "limits", "after", (char *)0), _exit(1); wait(&st);
    say("close many", syscall(SYS_close_range, 100, ~0u, 0)), printf("listed %d\n", listed() - before), say("the lowest", fcntl(p[0], F_DUPFD, 90)), say("again", dup(p[0]));
}
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    if (argc > 1 && !strcmp(argv[1], "after")) { printf("after exec %d %d %d %d\n", fcntl(1999, F_GETFD), fcntl(2000, F_GETFD), fcntl(4000, F_GETFD), fcntl(1048575, F_GETFD)); return 0; }
    if (argc > 1 && !strcmp(argv[1], "room")) { char *a = mmap(0, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); say("room beside a big stack", a != MAP_FAILED), printf("%d\n", deep(100) > 0), say("still", mmap(0, 1 << 20, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) != MAP_FAILED), say("as much as the limit", mmap(0, 20 << 20, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) != MAP_FAILED); return 0; }
    if (argc > 1) { struct rlimit l; getrlimit(RLIMIT_STACK, &l), printf("%s: stack %ld\n", argv[1], (long)l.rlim_cur); if (argc > 2) printf("%d\n", deep(100) > 0); return 0; }
    struct rlimit l; char b[4096] = {0};
    getrlimit(RLIMIT_STACK, &l), printf("stack %ld %ld\n", (long)l.rlim_cur, (long)l.rlim_max), getrlimit(RLIMIT_CORE, &l), printf("core %ld\n", (long)l.rlim_cur), say("no such limit", getrlimit(16, &l));
    set(RLIMIT_CORE, 5, 10), getrlimit(RLIMIT_CORE, &l), printf("core %ld %ld\n", (long)l.rlim_cur, (long)l.rlim_max), IN(getrlimit(RLIMIT_CORE, &l), printf("the child's %ld\n", (long)l.rlim_cur)); l = (struct rlimit){9, 3}, say("soft over hard", setrlimit(RLIMIT_CORE, &l));
    IN(setuid(5), set(RLIMIT_CORE, 10, 10), set(RLIMIT_CORE, 1, 2), set(RLIMIT_CORE, 1, 3), say("of another user", prlimit(1, RLIMIT_CORE, 0, &l)));
    int p = fork(); if (!p) { pause(); _exit(0); } struct rlimit n = {7, 8}; say("of a child", prlimit(p, RLIMIT_CORE, &n, &l)), printf("was %ld\n", (long)l.rlim_cur), prlimit(p, RLIMIT_CORE, 0, &l), printf("is %ld\n", (long)l.rlim_cur), kill(p, SIGKILL), waitpid(p, 0, 0), say("of nobody", prlimit(31999, RLIMIT_CORE, 0, &l));
    // Open files.
    IN(set(RLIMIT_NOFILE, 10, 20); int k; while ((k = open("/", O_RDONLY)) >= 0) p = k; printf("the last is %d, then %s\n", p, strerror(errno)), say("copy past it", fcntl(0, F_DUPFD, 15)), set(RLIMIT_NOFILE, 12, 20), say("two more", open("/", O_RDONLY)), say("beyond", (close(11), dup2(0, 12))));
    IN(for (int i = 5; i < 12; i++) dup2(0, i); say("close some", syscall(SYS_close_range, 6, 9, 0)), printf("%d%d%d%d\n", fcntl(5, F_GETFD) >= 0, fcntl(6, F_GETFD) >= 0, fcntl(9, F_GETFD) >= 0, fcntl(10, F_GETFD) >= 0), say("mark the rest", syscall(SYS_close_range, 10, ~0u, 4)), printf("%d %d\n", fcntl(5, F_GETFD), fcntl(10, F_GETFD)), say("backwards", syscall(SYS_close_range, 9, 3, 0)), say("strangely", syscall(SYS_close_range, 3, 9, 99)));
    IN(many());
    // Size of files.
    IN(set(RLIMIT_FSIZE, 6000, 6000), signal(SIGXFSZ, hit); int f = open("/size", O_CREAT | O_RDWR, 0600); say("fits", write(f, b, 4096)), say("the rest", write(f, b, 4096)), say("nothing", write(f, b, 1)), printf("told %d\n", got), say("before it", pwrite(f, b, 10, 5000)), say("cut across", pwrite(f, b, 100, 5950)));
    IN(set(RLIMIT_FSIZE, 10, 10); write(open("/size", O_WRONLY | O_APPEND), b, 1));
    // Memory.
    IN(set(RLIMIT_AS, 64 << 20, 64 << 20); say("fits", mmap(0, 16 << 20, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) != MAP_FAILED), printf("too much %d %s\n", mmap(0, 64 << 20, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == MAP_FAILED, strerror(errno)));
    // Stack: a new program gets the size that is set.
    IN(set(RLIMIT_STACK, 1 << 20, RLIM_INFINITY), execl("/limits", "limits", "small", "deep", NULL)); IN(set(RLIMIT_STACK, 256 << 10, RLIM_INFINITY), execl("/limits", "limits", "too small", "deep", NULL));
    // The address space counts what of the stack is in use.
    IN(set(RLIMIT_STACK, 256 << 20, RLIM_INFINITY), set(RLIMIT_AS, 20 << 20, 20 << 20), execl("/limits", "limits", "room", NULL));
    // Processes of a user.
    IN(setuid(77), set(RLIMIT_NPROC, 3, 3); int a = 0; while (a < 9 && (p = fork()) >= 0) { if (!p) { pause(); _exit(0); } a++; } printf("%d children, then %s\n", a, strerror(errno)), signal(SIGTERM, SIG_IGN), kill(-1, SIGTERM); while (wait(0) > 0) {});
    // Processor time: told at the soft limit, ended at the hard one.
    IN(signal(SIGXCPU, hit), set(RLIMIT_CPU, 1, 2); struct timespec t; do { for (volatile int i = 0; i < 1000000; i++) {} clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t); } while (!got && t.tv_sec < 5); printf("told: %d, after a second: %d\n", got, t.tv_sec == 1 || (t.tv_sec == 0 && t.tv_nsec > 900000000)); for (;;) {});
    mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0), set(RLIMIT_CORE, 5, 10); FILE *f = fopen("/proc/self/limits", "r"); while (fgets(b, 200, f)) if (strstr(b, "Limit") || strstr(b, "core") || strstr(b, "stack") || strstr(b, "nice")) fputs(b, stdout);
    puts("done"), tcdrain(1);
    return 0;
}
