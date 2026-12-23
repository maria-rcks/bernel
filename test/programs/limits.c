// Limits: what is set can be read back, and what is limited stops there. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/resource.h>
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
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    if (argc > 1) { struct rlimit l; getrlimit(RLIMIT_STACK, &l), printf("%s: stack %ld\n", argv[1], (long)l.rlim_cur); if (argc > 2) printf("%d\n", deep(100) > 0); return 0; }
    struct rlimit l; char b[4096] = {0};
    getrlimit(RLIMIT_STACK, &l), printf("stack %ld %ld\n", (long)l.rlim_cur, (long)l.rlim_max), getrlimit(RLIMIT_CORE, &l), printf("core %ld\n", (long)l.rlim_cur), say("no such limit", getrlimit(16, &l));
    set(RLIMIT_CORE, 5, 10), getrlimit(RLIMIT_CORE, &l), printf("core %ld %ld\n", (long)l.rlim_cur, (long)l.rlim_max), IN(getrlimit(RLIMIT_CORE, &l), printf("the child's %ld\n", (long)l.rlim_cur)); l = (struct rlimit){9, 3}, say("soft over hard", setrlimit(RLIMIT_CORE, &l));
    IN(setuid(5), set(RLIMIT_CORE, 10, 10), set(RLIMIT_CORE, 1, 2), set(RLIMIT_CORE, 1, 3), say("of another user", prlimit(1, RLIMIT_CORE, 0, &l)));
    int p = fork(); if (!p) { pause(); _exit(0); } struct rlimit n = {7, 8}; say("of a child", prlimit(p, RLIMIT_CORE, &n, &l)), printf("was %ld\n", (long)l.rlim_cur), prlimit(p, RLIMIT_CORE, 0, &l), printf("is %ld\n", (long)l.rlim_cur), kill(p, SIGKILL), waitpid(p, 0, 0), say("of nobody", prlimit(31999, RLIMIT_CORE, 0, &l));
    // Open files.
    IN(set(RLIMIT_NOFILE, 10, 20); int k; while ((k = open("/", O_RDONLY)) >= 0) p = k; printf("the last is %d, then %s\n", p, strerror(errno)), say("copy past it", fcntl(0, F_DUPFD, 15)), set(RLIMIT_NOFILE, 12, 20), say("two more", open("/", O_RDONLY)), say("beyond", (close(11), dup2(0, 12))));
    IN(for (int i = 5; i < 12; i++) dup2(0, i); say("close some", syscall(SYS_close_range, 6, 9, 0)), printf("%d%d%d%d\n", fcntl(5, F_GETFD) >= 0, fcntl(6, F_GETFD) >= 0, fcntl(9, F_GETFD) >= 0, fcntl(10, F_GETFD) >= 0), say("mark the rest", syscall(SYS_close_range, 10, ~0u, 4)), printf("%d %d\n", fcntl(5, F_GETFD), fcntl(10, F_GETFD)), say("backwards", syscall(SYS_close_range, 9, 3, 0)), say("strangely", syscall(SYS_close_range, 3, 9, 99)));
    // Size of files.
    IN(set(RLIMIT_FSIZE, 6000, 6000), signal(SIGXFSZ, hit); int f = open("/size", O_CREAT | O_RDWR, 0600); say("fits", write(f, b, 4096)), say("the rest", write(f, b, 4096)), say("nothing", write(f, b, 1)), printf("told %d\n", got), say("before it", pwrite(f, b, 10, 5000)), say("cut across", pwrite(f, b, 100, 5950)));
    IN(set(RLIMIT_FSIZE, 10, 10); write(open("/size", O_WRONLY | O_APPEND), b, 1));
    // Memory.
    IN(set(RLIMIT_AS, 64 << 20, 64 << 20); say("fits", mmap(0, 16 << 20, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) != MAP_FAILED), printf("too much %d %s\n", mmap(0, 64 << 20, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == MAP_FAILED, strerror(errno)));
    // Stack: a new program gets the size that is set.
    IN(set(RLIMIT_STACK, 1 << 20, RLIM_INFINITY), execl("/limits", "limits", "small", "deep", NULL)); IN(set(RLIMIT_STACK, 256 << 10, RLIM_INFINITY), execl("/limits", "limits", "too small", "deep", NULL));
    // Processes of a user.
    IN(setuid(77), set(RLIMIT_NPROC, 3, 3); int a = 0; while (a < 9 && (p = fork()) >= 0) { if (!p) { pause(); _exit(0); } a++; } printf("%d children, then %s\n", a, strerror(errno)), signal(SIGTERM, SIG_IGN), kill(-1, SIGTERM); while (wait(0) > 0) {});
    // Processor time: told at the soft limit, ended at the hard one.
    IN(signal(SIGXCPU, hit), set(RLIMIT_CPU, 1, 2); struct timespec t; do { for (volatile int i = 0; i < 1000000; i++) {} clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t); } while (!got && t.tv_sec < 5); printf("told: %d, after a second: %d\n", got, t.tv_sec == 1 || (t.tv_sec == 0 && t.tv_nsec > 900000000)); for (;;) {});
    mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0), set(RLIMIT_CORE, 5, 10); FILE *f = fopen("/proc/self/limits", "r"); while (fgets(b, 200, f)) if (strstr(b, "Limit") || strstr(b, "core") || strstr(b, "stack") || strstr(b, "nice")) fputs(b, stdout);
    puts("done"), tcdrain(1);
    return 0;
}
