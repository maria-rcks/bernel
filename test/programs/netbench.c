// Times what programs do with sockets within one machine, on bernel and Linux. As the first program:
//   netbench [tenths of a second per row] [pairs] [set] [only rows with this letter]
// The letters: b there and back, i to itself, o one way in large pieces, s in small ones, j joining.
// `set` 2 is the second set of sizes, which nobody looks at while tuning. Rows are as in fsbench.c: ns is time per
// operation as the whole machine sees it, smaller is better; MB/s is the opposite.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#define MUST(x) do { if ((long)(x) < 0) { printf("FAILED line %d %s: %s\n", __LINE__, #x, strerror(errno)); tcdrain(1); _exit(9); } } while (0)
static const char *only = "biosj"; static double limit = 0.2; static int many = 16, set = 1;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
enum { UNIX, TCP, UDP, UNIXD }; static const char *names[] = {"unix", "tcp", "udp", "unix datagram"};
static char big[1 << 17];
static volatile struct { int ready, go; double long_[64], did[64]; } *all;
static struct sockaddr_in at(int port) { return (struct sockaddr_in){AF_INET, htons(port), {htonl(INADDR_LOOPBACK)}}; }

// two ends that are joined
static void ends(int kind, int e[2]) {
    int one = 1; struct sockaddr_in a = at(0), b = at(0); socklen_t n = sizeof a;
    if (kind == UNIX || kind == UNIXD) { MUST(socketpair(AF_UNIX, kind == UNIX ? SOCK_STREAM : SOCK_DGRAM, 0, e)); return; }
    if (kind == UDP) { for (int i = 0; i < 2; i++) { MUST(e[i] = socket(AF_INET, SOCK_DGRAM, 0)); MUST(bind(e[i], (void *)(i ? &b : &a), n)); getsockname(e[i], (void *)(i ? &b : &a), &n); } MUST(connect(e[0], (void *)&b, n)); MUST(connect(e[1], (void *)&a, n)); return; }
    int l = socket(AF_INET, SOCK_STREAM, 0); MUST(bind(l, (void *)&a, n)); MUST(listen(l, 1)); getsockname(l, (void *)&a, &n); MUST(e[0] = socket(AF_INET, SOCK_STREAM, 0)); MUST(connect(e[0], (void *)&a, n)); MUST(e[1] = accept(l, 0, 0)); close(l);
    for (int i = 0; i < 2; i++) setsockopt(e[i], IPPROTO_TCP, TCP_NODELAY, &one, 4);
}
static void full(int s, char *b, long n) { while (n) { long z = read(s, b, n); if (z <= 0) _exit(0); b += z, n -= z; } }

static int size;
// the side that measures: returns how many operations it did
static double ask(int kind, int e[2]) { char b[70000]; long i = 0; double t = now(); do for (int k = 0; k < 16; k++, i++) { MUST(write(e[0], big, size)); full(e[0], b, size); } while (now() - t < limit); return i / (now() - t); }
static void answer(int kind, int e[2]) { char b[70000]; for (;;) { full(e[1], b, size); if (write(e[1], b, size) != size) _exit(0); } }
static double pour(int kind, int e[2]) { char b[1 << 17]; double t = now(); long got = 0, z; do for (int k = 0; k < 8; k++) { z = read(e[0], b, sizeof b); if (z <= 0) _exit(8); got += z; } while (now() - t < limit); return got / (now() - t) / 1e6; }
static void fill(int kind, int e[2]) { while (write(e[1], big, size) > 0); _exit(0); }
static double self(int kind, int e[2]) { char b[2000]; long i = 0; double t = now(); do for (int k = 0; k < 16; k++, i++) { MUST(write(e[0], big, size)); MUST(read(e[1], b, size)); } while (now() - t < limit); return i / (now() - t); }
static int port; static double joins(int kind, int e[2]) { struct sockaddr_in a = at(port); long i = 0; char c = 1; double t = now(); do for (int k = 0; k < 16; k++, i++) { int s = socket(AF_INET, SOCK_STREAM, 0); MUST(s); MUST(connect(s, (void *)&a, sizeof a)); MUST(write(s, &c, 1)); full(s, &c, 1); close(s); } while (now() - t < limit); return i / (now() - t); }

static double timed(int kind, int n, double (*f)(int, int *), void (*other)(int, int *)) {
    all->ready = all->go = 0; int others[64], k = 0, asks[64];
    for (int i = 0; i < n; i++) {
        int e[2]; ends(kind, e);
        if (other) { if (!(others[k++] = fork())) { close(e[0]); signal(SIGPIPE, SIG_IGN); other(kind, e); _exit(0); } }
        if (!(asks[i] = fork())) { if (other) close(e[1]); __sync_fetch_and_add(&all->ready, 1); while (!all->go) usleep(100); all->did[i] = f(kind, e); _exit(0); }
        close(e[0]), close(e[1]);
    }
    while (all->ready < n) usleep(1000);
    usleep(20000), all->go = 1; int bad = 0, x; double sum = 0;
    for (int i = 0; i < n; i++) { waitpid(asks[i], &x, 0); if (x) bad++; }
    // Not all of them hear that the other side has gone.
    for (int i = 0; i < k; i++) kill(others[i], 9), waitpid(others[i], &x, 0);
    if (bad) printf("FAILED: %d processes of a row\n", bad);
    for (int i = 0; i < n; i++) sum += all->did[i];
    return sum;
}
static void row(const char *what, int kind, int n, double v, const char *unit) { printf("row %s, %s x%d %.4g %s\n", names[kind], what, n, v, unit); }

int main(int argc, char **argv) {
    if (argc > 1) limit = atoi(argv[1]) / 10.0; if (argc > 2) many = atoi(argv[2]); if (argc > 3) set = atoi(argv[3]); if (argc > 4) only = argv[4];
    all = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); setvbuf(stdout, 0, _IOLBF, 0); memset(big, 7, sizeof big);
    int s = socket(AF_INET, SOCK_DGRAM, 0); struct ifreq r = {0}; strcpy(r.ifr_name, "lo"), r.ifr_flags = IFF_UP, ioctl(s, SIOCSIFFLAGS, &r), close(s);
    char what[99]; int small = set == 2 ? 200 : 1, piece = set == 2 ? 3000 : 1024;
    for (int n = 1; n <= many; n += n == 1 && many > 1 ? many - 1 : many) {
        if (strchr(only, 'b')) for (int k = UNIX; k <= UDP; k++) size = small, sprintf(what, "there and back, %d byte", size), row(what, k, n, 1e9 / timed(k, n, ask, answer), "ns");
        if (strchr(only, 'i')) for (int k = UDP; k <= UNIXD; k++) size = set == 2 ? 1000 : 100, sprintf(what, "to itself, %d bytes", size), row(what, k, n, 1e9 / timed(k, n, self, 0), "ns");
        if (strchr(only, 'o')) for (int k = UNIX; k <= TCP; k++) size = set == 2 ? 40000 : 1 << 17, sprintf(what, "one way, %d bytes a call", size), row(what, k, n, timed(k, n, pour, fill), "MB/s");
        if (strchr(only, 's')) for (int k = UNIX; k <= TCP; k++) size = piece, sprintf(what, "one way, %d bytes a call", size), row(what, k, n, timed(k, n, pour, fill), "MB/s");
        // connect, a byte each way, close
        if (!strchr(only, 'j')) continue;
        int l = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in a = at(0); socklen_t len = sizeof a; MUST(bind(l, (void *)&a, len)); MUST(listen(l, 512)); getsockname(l, (void *)&a, &len); port = ntohs(a.sin_port); int p[16];
        for (int i = 0; i < n; i++) if (!(p[i] = fork())) for (;;) { int c = accept(l, 0, 0); char x; MUST(c); if (read(c, &x, 1) == 1) MUST(write(c, &x, 1)); if (read(c, &x, 1)) _exit(7); close(c); }
        // the servers aren't children of a row, so a row can wait for all of its own
        all->ready = all->go = 0; int q[16]; for (int i = 0; i < n; i++) if (!(q[i] = fork())) { __sync_fetch_and_add(&all->ready, 1); while (!all->go) usleep(100); all->did[i] = joins(TCP, 0); _exit(0); }
        while (all->ready < n) usleep(1000); all->go = 1; double sum = 0; int x; for (int i = 0; i < n; i++) { waitpid(q[i], &x, 0); if (x) puts("FAILED: joins"); sum += all->did[i]; } row("join, a byte each way, close", TCP, n, 1e9 / sum, "ns"); for (int i = 0; i < n; i++) kill(p[i], 9), waitpid(p[i], &x, 0); close(l);
    }
    puts("netbench done"), tcdrain(1);
    return 0;
}
