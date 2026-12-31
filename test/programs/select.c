// select and pselect. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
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
static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static volatile int got;
static void hit(int s) { got++; }
static void look(const char *what, int n, const char *r, const char *w, long us) { // sets as lists of digits
    fd_set a, b; FD_ZERO(&a); FD_ZERO(&b); for (; *r; r++) FD_SET(*r - 'a' + 3, &a); for (; *w; w++) FD_SET(*w - 'a' + 3, &b);
    struct timeval t = {us / 1000000, us % 1000000}; long k = select(n, &a, &b, 0, us < 0 ? 0 : &t);
    printf("%s: %ld", what, k); if (k < 0) printf(" %s", strerror(errno)); printf(" [");
    for (int i = 3; i < 20; i++) if (FD_ISSET(i, &a)) putchar('a' + i - 3); printf("] ["); for (int i = 3; i < 20; i++) if (FD_ISSET(i, &b)) putchar('a' + i - 3); puts("]");
}
static unsigned char out[1 << 21], in[1 << 21];
// Thousands of descriptors, and sets that aren't given: what was in the kernel's memory before isn't asked for.
static void many(void) {
    static unsigned char set[1250], dirt[65536]; struct rlimit l = {10000, 10000}; int p[2], q[2]; struct timeval t = {0, 0}; setrlimit(RLIMIT_NOFILE, &l), pipe(p), dup2(p[0], 9000), memset(dirt, 0xff, sizeof dirt);
    for (int i = 0; i < 20; i++) { pipe(q); long w = write(q[1], dirt, sizeof dirt); while (w > 0) w -= read(q[0], dirt, w); close(q[0]), close(q[1]); }
    set[9000 / 8] = 1 << 9000 % 8, say("one of thousands", syscall(SYS_select, 9001, set, 0, 0, &t)), write(p[1], "x", 1), set[9000 / 8] = 1 << 9000 % 8, say("it has something", syscall(SYS_select, 9001, set, 0, 0, &t)), printf("it is that one %d\n", set[9000 / 8] == 1 << 9000 % 8), close(9000), close(p[0]), close(p[1]);
}
static void sizes(void) { // How much a pipe holds, and that nothing is lost when that changes.
    int p[2]; signal(SIGPIPE, SIG_IGN), pipe2(p, O_NONBLOCK), say("holds", fcntl(p[0], F_GETPIPE_SZ)); for (long i = 0; i < sizeof out; i++) out[i] = i * 7 + i / 4096;
    long ask[] = {0, 1, 5000, 65537, 1 << 20, (1 << 20) + 1, 0x80000001}; for (int i = 0; i < 7; i++) printf("asked for %ld, ", ask[i]), say("got", fcntl(p[1], F_SETPIPE_SZ, ask[i])), printf("then %d\n", fcntl(p[0], F_GETPIPE_SZ));
    say("not a pipe", fcntl(0x7fff, F_GETPIPE_SZ)); int f = open("/f", O_RDWR | O_CREAT, 0600); say("a file", fcntl(f, F_GETPIPE_SZ)), say("a file, set", fcntl(f, F_SETPIPE_SZ, 4096)), close(f);
    fcntl(p[0], F_SETPIPE_SZ, 1 << 20), say("all at once", write(p[1], out, sizeof out)), say("full", write(p[1], out, 1)), say("too small", fcntl(p[0], F_SETPIPE_SZ, 1 << 19)), say("back", read(p[0], in, sizeof in)), printf("right %d\n", !memcmp(in, out, 1 << 20)), close(p[0]), close(p[1]);
    long wrong = 0; for (int seed = 0; seed < 40; seed++) { srand(seed), pipe2(p, O_NONBLOCK); long w = 0, r = 0, z; for (int i = 0; i < 400; i++) switch (rand() % 3) {
        case 0: if (w < 1 << 20 && (z = write(p[1], out + w, 1 + rand() % (rand() % 4 ? 9000 : 200000))) > 0) w += z; break;
        case 1: if ((z = read(p[0], in + r, 1 + rand() % (rand() % 4 ? 9000 : 200000))) > 0) r += z; break;
        default: if (rand() % 4 == 0) fcntl(p[0], F_SETPIPE_SZ, 4096 << rand() % 9); }
        while ((z = read(p[0], in + r, sizeof in - r)) > 0) r += z; wrong += r != w || memcmp(in, out, w); close(p[0]), close(p[1]); }
    printf("sizes changed all the time, wrong %ld\n", wrong);
    pipe(p), fcntl(p[1], F_SETPIPE_SZ, 4096), write(p[1], out, 4096); if (!fork()) { usleep(30000), fcntl(p[1], F_SETPIPE_SZ, 8192), _exit(0); } say("room comes by growing", write(p[1], out, 4096)), wait(0);
    if (!fork()) { setuid(1000), say("a user, a lot", fcntl(p[0], F_SETPIPE_SZ, 1 << 20)), say("a user, too much", fcntl(p[0], F_SETPIPE_SZ, 1 << 21)), _exit(0); } wait(0), close(p[0]), close(p[1]);
    mkfifo("/named", 0600), f = open("/named", O_RDWR | O_NONBLOCK), say("with a name", fcntl(f, F_SETPIPE_SZ, 1 << 18)), say("holds it", write(f, out, sizeof out)), say("reads it", read(f, in, sizeof in)), printf("right %d\n", !memcmp(in, out, 1 << 18)), close(f), unlink("/named"), signal(SIGPIPE, SIG_DFL);
}
int main(void) {
    setvbuf(stdout, 0, _IOLBF, 0);
    int p[2], q[2]; pipe(p), pipe(q); // a reads what b writes, c what d writes
    look("nothing to read", 7, "a", "", 0), look("room to write", 7, "a", "b", 0), write(p[1], "x", 1), look("both", 7, "ac", "bd", 0), look("only the first few", 4, "ac", "bd", 0), look("nobody asks", 0, "", "", 0);
    char b[9]; read(p[0], b, 9); long t = ms(); look("a while", 7, "ac", "", 60000), t = ms() - t, printf("in time %d\n", t >= 58 && t < 3000);
    if (!fork()) { usleep(30000), write(q[1], "y", 1), _exit(0); } look("someone writes", 7, "ac", "", 5000000), wait(0), read(q[0], b, 9);
    if (!fork()) { usleep(30000), write(q[1], "y", 1), _exit(0); } look("without a limit", 7, "ac", "", -1), wait(0), read(q[0], b, 9);
    look("not open", 20, "aq", "", 0); int f = open("/f", O_RDWR | O_CREAT, 0600); look("a file is always ready", 9, "e", "e", 0), close(f);
    close(p[1]), look("the end can be read", 7, "a", "", 0), close(q[0]), signal(SIGPIPE, SIG_IGN), look("nobody reads", 7, "", "d", 0);
    fd_set r; FD_ZERO(&r); struct timeval tv = {0, 0}; say("below zero", select(-1, 0, 0, 0, &tv)), say("a bad address", select(5, (void *)8, 0, 0, &tv)), tv.tv_usec = -5, say("a strange time", select(0, 0, 0, 0, &tv)), say("higher than any", select(100000, 0, 0, 0, (tv = (struct timeval){0, 0}, &tv)));
    // What is left of the time.
    pipe(p); if (!fork()) { usleep(50000), write(p[1], "z", 1), _exit(0); } FD_SET(p[0], &r), tv = (struct timeval){5, 0}, say("in the middle", syscall(SYS_select, p[0] + 1, &r, 0, 0, &tv)), printf("time left %d\n", tv.tv_sec == 4), wait(0), read(p[0], b, 9);
    tv = (struct timeval){0, 20000}, syscall(SYS_select, 0, 0, 0, 0, &tv), printf("none left %ld %ld\n", (long)tv.tv_sec, (long)tv.tv_usec);
    // Signals.
    struct sigaction sa = {.sa_handler = hit, .sa_flags = SA_RESTART}; sigaction(SIGUSR1, &sa, 0); int me = getpid();
    if (!fork()) { usleep(30000), kill(me, SIGUSR1), _exit(0); } FD_ZERO(&r); FD_SET(p[0], &r), say("a signal ends it", select(p[0] + 1, &r, 0, 0, 0)), printf("handled %d, asked still %d\n", got, FD_ISSET(p[0], &r) != 0), wait(0);
    sigset_t set, none; sigemptyset(&none), sigemptyset(&set), sigaddset(&set, SIGUSR1), sigprocmask(SIG_BLOCK, &set, 0), kill(me, SIGUSR1); struct timespec ts = {0, 30000000};
    say("blocked", pselect(p[0] + 1, &r, 0, 0, &ts, 0)), printf("handled %d\n", got); FD_SET(p[0], &r), say("let in for the call", pselect(p[0] + 1, &r, 0, 0, &ts, &none)), printf("handled %d\n", got), sigprocmask(SIG_BLOCK, 0, &set), printf("blocked again %d\n", sigismember(&set, SIGUSR1));
    kill(me, SIGUSR1), write(p[1], "x", 1), FD_SET(p[0], &r), say("something to read comes first", pselect(p[0] + 1, &r, 0, 0, &ts, &none)), printf("handled %d\n", got);
    struct { const sigset_t *s; size_t n; } odd = {&none, 4}; say("a mask of a strange size", syscall(SYS_pselect6, 0, 0, 0, 0, &ts, &odd)), odd.s = 0, say("no mask, any size", syscall(SYS_pselect6, 0, 0, 0, 0, &ts, &odd));
    // Other files.
    int e = eventfd(0, 0); FD_ZERO(&r); FD_SET(e, &r); fd_set w = r; tv = (struct timeval){0, 0}; say("an event", select(e + 1, &r, &w, 0, &tv)), printf("%d %d\n", FD_ISSET(e, &r) != 0, FD_ISSET(e, &w) != 0);
    mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mkdir("/dev/pts", 0755), mount("pts", "/dev/pts", "devpts", 0, 0);
    int m = open("/dev/ptmx", O_RDWR | O_NOCTTY), zero = 0, no; char name[32]; ioctl(m, TIOCSPTLCK, &zero), ioctl(m, TIOCGPTN, &no), sprintf(name, "/dev/pts/%d", no); int s = open(name, O_RDWR | O_NOCTTY);
    FD_ZERO(&r); FD_SET(s, &r), say("nothing typed", select(s + 1, &r, 0, 0, &tv)), write(m, "li", 2), usleep(20000), FD_SET(s, &r), say("half a line", select(s + 1, &r, 0, 0, &tv)), write(m, "ne\n", 3), usleep(20000), FD_SET(s, &r), say("a line", select(s + 1, &r, 0, 0, &tv));
    many(), sizes(), puts("done"), tcdrain(1);
    return 0;
}
