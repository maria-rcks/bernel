// Knows the right answers itself: every line is a comparison, and the program fails if one is wrong. The other
// programs show what happens and leave the judging to test/expected. This one needs nothing to compare with.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static int wrong, all;
static void judge(const char *what, long is, long must) { all++; if (is != must) wrong++, printf("WRONG %s: %ld, must be %ld\n", what, is, must); }
#define IS(what, is, must) judge(what, (long)(is), (long)(must))
#define TRUE(what, is) IS(what, !!(is), 1)
#define FAILS(what, call, why) (errno = 0, fails(what, (long)(call), why))
static void fails(const char *what, long is, int why) { int e = errno; judge(what, is, -1), judge(what, e, why); }
static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static long used(int who) { struct rusage u; getrusage(who, &u); return u.ru_utime.tv_sec * 1000 + u.ru_utime.tv_usec / 1000 + u.ru_stime.tv_sec * 1000 + u.ru_stime.tv_usec / 1000; }
// Until it was given that much time itself, however crowded the machine is. Half a minute is too long for any.
static long work(long n) { long end = ms() + 30000, from = used(RUSAGE_SELF); while (used(RUSAGE_SELF) - from < n && ms() < end) for (volatile int i = 0; i < 2000000; i++) {} return ms() - end + 30000; }
static long used_itself(void) { struct rusage u; getrusage(RUSAGE_SELF, &u); return u.ru_utime.tv_sec * 1000 + u.ru_utime.tv_usec / 1000; }
static volatile int got;
static void hit(int s) { got = s; }
static unsigned char a[200000], b[200000];

int main(void) {
    setvbuf(stdout, 0, _IOLBF, 0);
    int p[2], q[2], s, pid, me = getpid(); long v[4], t, f;
    // Who is who. The child tells its own numbers, and the parent knows them from fork.
    pipe(p), pipe(q); pid = fork();
    if (!pid) { v[0] = getpid(), v[1] = getppid(), v[2] = syscall(SYS_gettid), v[3] = getpgrp(); write(p[1], v, sizeof v), _exit(77); }
    IS("bytes from the child", read(p[0], v, sizeof v), sizeof v), IS("the child's number", v[0], pid), IS("its parent's", v[1], me), IS("its first thread's", v[2], pid), IS("its group", v[3], getpgrp());
    IS("wait", waitpid(pid, &s, 0), pid), IS("status", s, 77 << 8), FAILS("no more children", wait(&s), ECHILD);
    pid = fork(); if (!pid) { kill(getpid(), SIGKILL); _exit(1); } waitpid(pid, &s, 0), IS("killed", s, SIGKILL);
    // This test may itself be process 1, so also ask one whose parent is another.
    pid = fork(); if (!pid) { int own = getpid(), t = fork(); if (!t) _exit(getppid() != own); waitpid(t, &s, 0), _exit(s != 0 || t == own); } waitpid(pid, &s, 0), IS("a grandchild's parent", s, 0);
    IS("me, still", getpid(), me), IS("group of 0", getpgid(0), getpgid(me)), IS("session of 0", getsid(0), getsid(me));
    // Users: root may become anyone, and then no one else.
    IS("user", getuid(), 0), IS("effective user", geteuid(), 0), IS("group", getgid(), 0);
    pid = fork(); if (!pid) { int w = setgid(33) || setuid(21) || getuid() != 21 || geteuid() != 21 || getgid() != 33 || getegid() != 33 || setuid(0) != -1 || errno != EPERM; _exit(w); } waitpid(pid, &s, 0), IS("another user", s, 0);
    pid = fork(); if (!pid) { setsid(); _exit(getsid(0) != getpid() || getpgrp() != getpid()); } waitpid(pid, &s, 0), IS("a new session", s, 0);
    // Files: what goes in comes out, at any size and place.
    for (int i = 0; i < sizeof a; i++) a[i] = i * 7 + i / 251;
    f = open("/some-file", O_RDWR | O_CREAT | O_TRUNC, 0600); TRUE("open", f >= 0); IS("write", write(f, a, sizeof a), sizeof a), IS("place", lseek(f, 0, SEEK_CUR), sizeof a), IS("back", lseek(f, 0, SEEK_SET), 0);
    IS("read", read(f, b, sizeof b), sizeof b), IS("the same bytes", memcmp(a, b, sizeof a), 0), IS("the end", read(f, b, 1), 0);
    for (int i = 0; i < 200; i++) { long at = i * 997 % 190000, n = 1 + i * 211 % 9999; memset(b, 0, n); if (pread(f, b, n, at) != n || memcmp(b, a + at, n)) { IS("a piece", i, -1); break; } } all++;
    struct stat st; fstat(f, &st), IS("size", st.st_size, sizeof a), IS("links", st.st_nlink, 1), IS("mode", st.st_mode, S_IFREG | 0600), IS("cut", ftruncate(f, 5), 0), IS("less", pread(f, b, 99, 0), 5), IS("longer", ftruncate(f, 9), 0), IS("zeros", (pread(f, b, 9, 0), b[4] == a[4] && !b[5] && !b[8]), 1);
    struct iovec o[3] = {{"ab", 2}, {"", 0}, {"cde", 3}}; IS("in pieces", writev(open("/pieces", O_RDWR | O_CREAT, 0600), o, 3), 5), IS("read them", read(open("/pieces", O_RDONLY), b, 9), 5), IS("in order", memcmp(b, "abcde", 5), 0);
    unlink("/some-file"), fstat(f, &st), IS("no links", st.st_nlink, 0), FAILS("gone", open("/some-file", O_RDONLY), ENOENT), FAILS("closed", read(400, b, 1), EBADF), FAILS("bad address", pread(f, (void *)8, 1, 0), EFAULT);
    s = dup(f), TRUE("a copy", s != f && s >= 0), lseek(f, 3, SEEK_SET), IS("shares the place", lseek(s, 0, SEEK_CUR), 3), IS("dup2", dup2(f, 77), 77), close(f), IS("outlives it", lseek(77, 0, SEEK_CUR), 3);
    // Memory.
    char *m = mmap(0, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), *sh = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); int z = 0; for (int i = 0; i < 1 << 20; i += 512) z |= m[i]; IS("new memory", z, 0);
    m[0] = 1, sh[0] = 1, pid = fork(); if (!pid) { int w = m[0] != 1 || sh[0] != 1; m[0] = 2, sh[0] = 2; _exit(w); } waitpid(pid, &s, 0), IS("the child had it", s, 0), IS("its own copy", m[0], 1), IS("shared", sh[0], 2);
    pid = fork(); if (!pid) { mprotect(m, 4096, PROT_READ); *(volatile char *)m = 3; _exit(0); } waitpid(pid, &s, 0), IS("read-only", s & 127, SIGSEGV);
    pid = fork(); if (!pid) { *m = (char)0xc3; ((void (*)(void))m)(); _exit(0); } waitpid(pid, &s, 0), IS("not to run", s & 127, SIGSEGV);
    // Signals.
    signal(SIGUSR1, hit), kill(me, SIGUSR1), IS("handled", got, SIGUSR1), got = 0; sigset_t u, old; sigemptyset(&u), sigaddset(&u, SIGUSR1), sigprocmask(SIG_BLOCK, &u, &old), IS("none blocked before", sigismember(&old, SIGUSR1), 0), kill(me, SIGUSR1), IS("blocked", got, 0), sigpending(&old), IS("pending", sigismember(&old, SIGUSR1), 1), sigprocmask(SIG_UNBLOCK, &u, 0), IS("let in", got, SIGUSR1);
    FAILS("no such process", kill(32000, 0), ESRCH), FAILS("no such signal", kill(me, 99), EINVAL);
    // Time: a sleep takes at least what it says, clocks go forward, and processor time runs only while working.
    t = ms(), usleep(50000), t = ms() - t, TRUE("sleeps long enough", t >= 49), TRUE("and not for ever", t < 10000);
    struct timespec x, y; clock_gettime(CLOCK_MONOTONIC, &x); for (int i = 0; i < 100000; i++) { clock_gettime(CLOCK_MONOTONIC, &y); if (y.tv_sec < x.tv_sec || (y.tv_sec == x.tv_sec && y.tv_nsec < x.tv_nsec)) { IS("goes back", i, -1); break; } x = y; } all++;
    TRUE("a year we know", time(0) > 1700000000 && time(0) < 4000000000);
    long before = used_itself(), took = work(150), worked = used_itself() - before; TRUE("working counts", worked >= 100), TRUE("but not more than went by", worked <= took + 20); before = used(RUSAGE_SELF), usleep(200000), TRUE("sleeping doesn't", used(RUSAGE_SELF) - before < 50);
    pid = fork(); if (!pid) { work(150); _exit(0); } waitpid(pid, 0, 0), TRUE("a child's work", used(RUSAGE_CHILDREN) >= 100);
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &x), usleep(100000), clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &y), TRUE("its clock stands still", (y.tv_sec - x.tv_sec) * 1000 + (y.tv_nsec - x.tv_nsec) / 1000000 < 50);
    // Pipes.
    pipe(p), IS("in", write(p[1], a, 60000), 60000), IS("out", read(p[0], b, 70000), 60000), IS("the same", memcmp(a, b, 60000), 0), close(p[1]), IS("no writer", read(p[0], b, 9), 0); signal(SIGPIPE, SIG_IGN), pipe(p), close(p[0]); FAILS("no reader", write(p[1], b, 9), EPIPE);
    FAILS("no such call", syscall(9999), ENOSYS);
    printf("%d of %d answers wrong\n", wrong, all), tcdrain(1);
    return wrong != 0;
}
