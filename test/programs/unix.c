// Unix sockets, printed so that the output can be compared with Linux: streams, datagrams and sequenced packets, names,
// waiting, closing, credentials and descriptors passed along. At the end many processes at once, every byte checked.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
// Several of these may run at once, so abstract names end in this program's number, which isn't printed.
static char own[12]; static int ownlen;
static struct sockaddr_un addr(const char *p) { struct sockaddr_un a = {.sun_family = AF_UNIX}; if (*p == '@') sprintf(a.sun_path + 1, "%s%s", p + 1, own); else strcpy(a.sun_path, p); return a; }
static socklen_t len(const char *p) { return offsetof(struct sockaddr_un, sun_path) + strlen(p) + (*p == '@' ? ownlen : 1); }
static int binds(int s, const char *p) { struct sockaddr_un a = addr(p); return bind(s, (void *)&a, len(p)); }
static int joins(int s, const char *p) { struct sockaddr_un a = addr(p); return connect(s, (void *)&a, len(p)); }
static void named(const char *what, int s, int other) {
    struct sockaddr_un a; memset(&a, 'x', sizeof a); socklen_t n = sizeof a;
    int r = other ? getpeername(s, (void *)&a, &n) : getsockname(s, (void *)&a, &n);
    if (r) { say(what, -1); return; }
    if (n > 2 && !a.sun_path[0]) n -= ownlen;
    printf("%s: length %d family %d '%s%.*s'\n", what, n, a.sun_family, n > 2 && !a.sun_path[0] ? "@" : "", n > 2 ? (int)n - 2 - !a.sun_path[0] - !!a.sun_path[0] : 0, n > 2 ? a.sun_path + !a.sun_path[0] : "");
}
static long gets_(int s, int flags) { char b[100] = {0}; long r = recv(s, b, 99, flags); if (r >= 0) printf("got '%s' ", b); return r; }
static int ready(int s) { struct pollfd p = {s, POLLIN | POLLOUT | POLLRDHUP, 0}; poll(&p, 1, 0); return p.revents; }
static long pass(int s, const void *data, size_t n, int *fds, int k, int flags) {
    struct iovec v = {(void *)data, n}; char c[CMSG_SPACE(sizeof(int) * 300)] = {0};
    struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1};
    if (k) { m.msg_control = c, m.msg_controllen = CMSG_SPACE(k * 4); struct cmsghdr *h = CMSG_FIRSTHDR(&m); h->cmsg_level = SOL_SOCKET, h->cmsg_type = SCM_RIGHTS, h->cmsg_len = CMSG_LEN(k * 4); memcpy(CMSG_DATA(h), fds, k * 4); }
    return sendmsg(s, &m, flags);
}
static long take(int s, int *fds, int room, int flags, int quiet) {
    char b[100] = {0}, c[2000]; struct iovec v = {b, 99}; struct sockaddr_un a; int k = 0;
    struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1, .msg_control = c, .msg_controllen = room < 0 ? sizeof c : (size_t)room, .msg_name = &a, .msg_namelen = sizeof a};
    long r = recvmsg(s, &m, flags); if (r < 0) return r;
    if (!quiet) printf("'%s' flags %x", b, m.msg_flags & ~MSG_CMSG_CLOEXEC);
    for (struct cmsghdr *h = CMSG_FIRSTHDR(&m); h; h = CMSG_NXTHDR(&m, h)) {
        if (h->cmsg_type == SCM_RIGHTS) { int n = (h->cmsg_len - CMSG_LEN(0)) / 4; for (int i = 0; i < n; i++) fds[k++] = ((int *)CMSG_DATA(h))[i]; if (!quiet) printf(" fds %d", n); }
        if (h->cmsg_type == SCM_CREDENTIALS && !quiet) { struct ucred *u = (void *)CMSG_DATA(h); printf(" creds mine %d uid %d gid %d", u->pid == getpid(), u->uid, u->gid); }
    }
    if (!quiet) puts("");
    return r;
}
static void creds(const char *what, int s) { struct ucred u; socklen_t n = sizeof u; if (getsockopt(s, SOL_SOCKET, SO_PEERCRED, &u, &n)) say(what, -1); else printf("%s: mine %d uid %d gid %d\n", what, u.pid == getpid(), (int)u.uid, (int)u.gid); }
static int opt(int s, int o) { int v = -1; socklen_t n = 4; if (getsockopt(s, SOL_SOCKET, o, &v, &n)) return -1; return v; }
static int got; static void on(int s) { got = s; }
static unsigned char pat(unsigned long i, int who) { return (i * 7 + i / 251 + who * 13); }
// ---- what goes wrong only when two are at it at the same moment

// Small writes of counted bytes, and a reader that takes odd sizes. No byte may be lost, doubled or out of order.
struct stream { int fd[2]; double until; unsigned long sent, got, wrong; unsigned seed; };
static double clock_(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static unsigned char nth(unsigned long n) { return n * 0x9e3779b97f4a7c15ul >> 56; }
static void *bytes_out(void *x) {
    struct stream *t = x; unsigned char b[64]; unsigned seed = t->seed;
    while (clock_() < t->until) for (int k = 0; k < 200; k++) { int n = 1 + rand_r(&seed) % 40; for (int i = 0; i < n; i++) b[i] = nth(t->sent + i); for (int at = 0, r; at < n; at += r) { if ((r = write(t->fd[0], b + at, n - at)) < 0) { t->wrong++; return 0; } t->sent += r; } }
    shutdown(t->fd[0], SHUT_WR); return 0;
}
static void *bytes_in(void *x) {
    struct stream *t = x; unsigned char b[80]; unsigned seed = t->seed * 7 + 1; long r;
    while ((r = read(t->fd[1], b, 1 + rand_r(&seed) % 61)) > 0) for (long i = 0; i < r; i++) if (b[i] != nth(t->got++)) t->wrong++;
    return 0;
}
static int bytes(double seconds, int pairs, int tell) {
    struct stream *t = calloc(pairs, sizeof *t); pthread_t w[64], d[64]; unsigned long sent = 0, got = 0, wrong = 0;
    for (int i = 0; i < pairs; i++) socketpair(AF_UNIX, SOCK_STREAM, 0, t[i].fd), t[i].until = clock_() + seconds, t[i].seed = i + 1, pthread_create(&w[i], 0, bytes_out, &t[i]), pthread_create(&d[i], 0, bytes_in, &t[i]);
    for (int i = 0; i < pairs; i++) pthread_join(w[i], 0), pthread_join(d[i], 0), sent += t[i].sent, got += t[i].got, wrong += t[i].wrong;
    if (tell) printf("bytes sent %lu, missing %ld, wrong %lu\n", sent, (long)(sent - got), wrong);
    free(t); return sent != got || wrong;
}
// A reader that comes in the moment a message arrives closes what came with it, and that waits. It must have left the queue
// of the socket for good then, or the next reader there is never woken.
static int first[2], second[2]; static atomic_int got_it;
static void *reader(void *x) { char c; if (read(first[1], &c, 1) == 1 && !x) (void)!read(second[1], &c, 1); else got_it = 1; return 0; }
static void two_readers(void) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)}; socklen_t n = sizeof a; int l = socket(AF_INET, SOCK_STREAM, 0), c = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0), o; static char big[1 << 16]; pthread_t t, u;
    bind(l, (void *)&a, n), listen(l, 1), getsockname(l, (void *)&a, &n), connect(c, (void *)&a, n), o = accept(l, 0, 0); while (send(c, big, sizeof big, 0) > 0) ;
    struct linger wait = {1, 1}; setsockopt(c, SOL_SOCKET, SO_LINGER, &wait, sizeof wait); socketpair(AF_UNIX, SOCK_STREAM, 0, first), socketpair(AF_UNIX, SOCK_STREAM, 0, second);
    pthread_create(&t, 0, reader, 0); usleep(10000); pass(first[0], "1", 1, &c, 1, 0), close(c); usleep(1500000);
    pthread_create(&u, 0, reader, &u); usleep(100000); (void)!write(first[0], "2", 1); for (int i = 0; i < 1000 && !got_it; i++) usleep(1000);
    printf("the next reader is woken: %d\n", got_it); (void)!write(second[0], "3", 1); pthread_join(t, 0); if (got_it) pthread_join(u, 0); close(l), close(o), close(first[0]), close(first[1]), close(second[0]), close(second[1]);
}
// Two datagram sockets of a pair, one full: who waits for room there hears of it, with `poll` and in `send`.
static int grams[2];
static void *empties(void *x) { char b[100]; usleep(50000); while (recv(grams[1], b, 100, MSG_DONTWAIT) > 0) ; return x; }
static void room_again(void) {
    for (int way = 0; way < 2; way++) {
        pthread_t t; int n = 0; socketpair(AF_UNIX, SOCK_DGRAM, 0, grams); while (send(grams[0], "x", 1, MSG_DONTWAIT) == 1) n++;
        struct pollfd q = {grams[0], POLLOUT, 0}; int before = poll(&q, 1, 0); pthread_create(&t, 0, empties, 0); struct timeval two = {2, 0}; setsockopt(grams[0], SOL_SOCKET, SO_SNDTIMEO, &two, sizeof two);
        double began = clock_(); long then = way ? send(grams[0], "y", 1, 0) : (long)poll(&q, 1, 2000); // At the end of its time `poll` would find room in any case.
        printf("a full pair: ready %d, %s %ld, at once %d\n", before, way ? "sends then" : "ready then", then, clock_() - began < 1); pthread_join(t, 0), close(grams[0]), close(grams[1]);
    }
}
// Calls that fail after they made descriptors, while another thread closes those.
static atomic_int enough; static int lowest;
static void *closes(void *x) { while (!enough) for (int i = 0; i < 3; i++) close(lowest + i); return x; }
static void taken_back(void) {
    pthread_t t; int p[2], odd = 0; lowest = dup(1), close(lowest); pthread_create(&t, 0, closes, 0);
    for (double end = clock_() + 0.5; clock_() < end;) for (int i = 0; i < 100; i++) { if (pipe((int *)8) != -1 || errno != EFAULT) odd++; if (socketpair(AF_UNIX, SOCK_STREAM, 0, (int *)8) != -1 || errno != EFAULT) odd++; if (i % 10 == 0 && (syscall(SYS_clone, 0x1000 | SIGCHLD, 0, 8, 0, 0) != -1 || errno != EFAULT)) odd++; }
    enough = 1, pthread_join(t, 0); p[0] = dup(1); printf("taken back: odd answers %d, the lowest is free again %d\n", odd, p[0] == lowest); close(p[0]);
}
static int cross[2];
static void *crosses(void *x) { long me = (long)x, odd = 0; for (int i = 0; i < 3000; i++) if (joins(cross[me], me ? "@left" : "@right") != -1 || errno != ECONNREFUSED) odd++; return (void *)odd; }
static void to_itself(void) { int s = socket(AF_UNIX, SOCK_STREAM, 0); binds(s, "@self"), say("connects to itself", joins(s, "@self")), close(s); cross[0] = socket(AF_UNIX, SOCK_STREAM, 0), cross[1] = socket(AF_UNIX, SOCK_STREAM, 0), binds(cross[0], "@left"), binds(cross[1], "@right"); pthread_t t[2]; void *odd[2]; for (long i = 0; i < 2; i++) pthread_create(&t[i], 0, crosses, (void *)i); pthread_join(t[0], odd), pthread_join(t[1], odd + 1); printf("two to each other: odd answers %ld\n", (long)odd[0] + (long)odd[1]); close(cross[0]), close(cross[1]); }
// Sockets that pass no descriptors take them and let go of them.
static void nowhere(const char *what, int s) { int p[2]; (void)!pipe(p); long r = pass(s, "x", 1, &p[1], 1, 0); close(p[1]); struct pollfd q = {p[0], POLLIN, 0}; poll(&q, 1, 100); (void)r, printf("descriptors over %s: let go of %d\n", what, !!(q.revents & POLLHUP)); close(p[0]); }
static void go_nowhere(void) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)}; socklen_t n = sizeof a; int l = socket(AF_INET, SOCK_STREAM, 0), c = socket(AF_INET, SOCK_STREAM, 0), u = socket(AF_INET, SOCK_DGRAM, 0), k = socket(AF_NETLINK, SOCK_RAW, 0);
    bind(l, (void *)&a, n), listen(l, 1), getsockname(l, (void *)&a, &n), connect(c, (void *)&a, n), nowhere("tcp", c); a.sin_port = 0, bind(u, (void *)&a, n), getsockname(u, (void *)&a, &n), connect(u, (void *)&a, n), nowhere("udp", u), nowhere("netlink", k); close(l), close(c), close(u), close(k);
}
// Each in a process of its own, which may hang.
static void within(const char *what, void (*f)(void)) { fflush(stdout); pid_t k = fork(); if (!k) { f(), fflush(stdout), _exit(0); } for (int i = 0, st; i < 1000; i++) { if (waitpid(k, &st, WNOHANG) == k) return; usleep(10000); } printf("%s: hangs\n", what); kill(k, SIGKILL); }
int main(int argc, char **argv) {
    // `unix bytes SECONDS PAIRS`: only that.
    if (argc > 2 && !strcmp(argv[1], "bytes")) return bytes(atof(argv[2]), argc > 3 ? atoi(argv[3]) : 4, 1);
    setvbuf(stdout, 0, _IOLBF, 0); signal(SIGPIPE, on);
    ownlen = sprintf(own, "-%d", getpid()); char home[30]; sprintf(home, "/unix%s", own); mkdir(home, 0755), chdir(home);
    int p[2], q[2], s, c, a, fds[300]; char big[70000];
    // pairs
    say("pair", socketpair(AF_UNIX, SOCK_STREAM, 0, p)), say("write", write(p[0], "hello", 5)), say("send", send(p[0], " you", 4, 0)), say("peek", gets_(p[1], MSG_PEEK)), say("some", recv(p[1], big, 3, 0)), say("rest", gets_(p[1], 0));
    say("nothing yet", recv(p[1], big, 5, MSG_DONTWAIT)), printf("ready %x %x\n", ready(p[0]), ready(p[1])), write(p[0], "abc", 3), printf("ready %x\n", ready(p[1])); int n; ioctl(p[1], FIONREAD, &n), say("waiting", n);
    creds("peer of a pair", p[0]), named("name", p[0], 0), named("peer", p[0], 1);
    say("shut writing", shutdown(p[0], SHUT_WR)), printf("ready %x %x\n", ready(p[0]), ready(p[1])), say("read the last", gets_(p[1], 0)), say("the end", gets_(p[1], 0)), say("write after", send(p[0], "x", 1, MSG_NOSIGNAL)), say("signal", got), say("again", write(p[0], "x", 1)), say("signal", got);
    say("other way still", write(p[1], "back", 4)), say("read", gets_(p[0], 0)), say("close", close(p[1])), printf("ready %x\n", ready(p[0])), say("read", gets_(p[0], 0)), close(p[0]);
    socketpair(AF_UNIX, SOCK_STREAM, 0, p), write(p[0], "unread", 6), close(p[1]), printf("ready %x\n", ready(p[0])), say("reset", recv(p[0], big, 5, 0)), say("then", recv(p[0], big, 5, 0)), say("write", send(p[0], "x", 1, MSG_NOSIGNAL)), close(p[0]);
    struct stat st; socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, p), fstat(p[0], &st), printf("mode %o cloexec %d nonblock %d\n", st.st_mode, fcntl(p[0], F_GETFD), !!(fcntl(p[0], F_GETFL) & O_NONBLOCK)), say("seek", lseek(p[0], 0, 0)), say("pread", pread(p[0], big, 1, 0)), say("empty", read(p[0], big, 1));
    long sum = 0, r; memset(big, 1, sizeof big); while ((r = write(p[0], big, sizeof big)) > 0) sum += r; say("full", r), say("a lot fits", sum > 100000 && sum < 2000000), printf("ready %x\n", ready(p[0]) & POLLOUT); long back = 0; while ((r = read(p[1], big, sizeof big)) > 0) back += r; say("all came", back == sum), printf("ready %x\n", ready(p[0]) & POLLOUT), close(p[0]), close(p[1]);
    // names
    say("socket", (s = socket(AF_UNIX, SOCK_STREAM, 0)) >= 0), named("no name", s, 0), named("no peer", s, 1), say("listen without", listen(s, 1)), say("accept without", accept(s, 0, 0)), say("read without", read(s, big, 1)), say("write without", send(s, "x", 1, MSG_NOSIGNAL)), printf("ready %x\n", ready(s));
    umask(022), say("bind", binds(s, "sock")), lstat("sock", &st), printf("mode %o\n", st.st_mode), named("name", s, 0), say("bind again", binds(s, "other")), say("in use", binds(c = socket(AF_UNIX, SOCK_STREAM, 0), "sock")), say("a file", binds(c, "/")), say("nowhere", binds(c, "/no/where")), say("open it", open("sock", O_RDWR));
    say("refused", joins(c, "sock")), say("listen", listen(s, 1)), say("connect", joins(c, "sock")), say("twice", joins(c, "sock")), printf("ready %x %x\n", ready(s), ready(c)), say("write early", write(c, "early", 5)), say("connect a listening one", joins(s, "sock"));
    struct sockaddr_un from; socklen_t fl = sizeof from; say("accept", (a = accept4(s, (void *)&from, &fl, SOCK_CLOEXEC)) >= 0), printf("from length %d\n", fl), say("read", gets_(a, 0)), named("client's peer", c, 1), named("server's name", a, 0), named("server's peer", a, 1), creds("client's peer", c), creds("server's peer", a), say("listening", opt(s, SO_ACCEPTCONN)), say("not", opt(a, SO_ACCEPTCONN));
    int e[4]; for (int i = 0; i < 4; i++) e[i] = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0), say("fill", joins(e[i], "sock")); say("take one", close(accept(s, 0, 0))), say("room again", joins(e[2], "sock")), fcntl(s, F_SETFL, O_NONBLOCK), close(accept(s, 0, 0)), close(accept(s, 0, 0)), say("none left", accept(s, 0, 0));
    say("first is closed", (joins(e[3], "sock"), close(s), gets_(e[3], 0))), say("refused", joins(socket(AF_UNIX, SOCK_STREAM, 0), "sock")), say("the file stays", access("sock", F_OK)), say("unlink", unlink("sock")), say("no file", joins(socket(AF_UNIX, SOCK_STREAM, 0), "sock")); for (int i = 0; i < 4; i++) close(e[i]); say("still joined", write(c, "z", 1)), close(a), close(c);
    s = socket(AF_UNIX, SOCK_STREAM, 0), say("abstract", binds(s, "@name")), named("name", s, 0), say("taken", binds(socket(AF_UNIX, SOCK_STREAM, 0), "@name")), listen(s, 5), c = socket(AF_UNIX, SOCK_STREAM, 0), say("connect", joins(c, "@name")), say("longer isn't it", joins(socket(AF_UNIX, SOCK_STREAM, 0), "@name2")), say("other type", joins(socket(AF_UNIX, SOCK_DGRAM, 0), "@name")), close(s), say("free again", binds(s = socket(AF_UNIX, SOCK_STREAM, 0), "@name")), close(s), close(c);
    struct sockaddr_un any = {.sun_family = AF_UNIX}; s = socket(AF_UNIX, SOCK_DGRAM, 0), say("bind any", bind(s, (void *)&any, 2)); fl = sizeof from, getsockname(s, (void *)&from, &fl), printf("length %d starts with zero %d\n", fl, !from.sun_path[0]), close(s);
    // datagrams
    s = socket(AF_UNIX, SOCK_DGRAM, 0), c = socket(AF_UNIX, SOCK_DGRAM, 0), say("bind", binds(s, "d")); struct sockaddr_un to = addr("d"); say("sendto", sendto(c, "one", 3, 0, (void *)&to, len("d"))), say("empty one", sendto(c, "", 0, 0, (void *)&to, len("d"))), say("longer", sendto(c, "a longer one", 12, 0, (void *)&to, len("d"))), ioctl(s, FIONREAD, &n), say("first is", n);
    fl = sizeof from, say("recvfrom", recvfrom(s, big, 99, 0, (void *)&from, &fl)), printf("from length %d\n", fl), say("the empty one", recv(s, big, 99, 0)), say("cut", recv(s, big, 4, MSG_TRUNC)), say("the rest is lost", recv(s, big, 99, MSG_DONTWAIT)), say("bind the client", binds(c, "c")), say("connect", joins(c, "d")), say("send", send(c, "with name", 9, 0)), fl = sizeof from, recvfrom(s, big, 99, 0, (void *)&from, &fl), printf("from '%s' length %d\n", from.sun_path, fl);
    say("answer", sendto(s, "back", 4, 0, (void *)&from, fl)), say("read", gets_(c, 0)), say("too long", send(c, big, sizeof big * 3, 0) < 0 && errno == ENOBUFS ? -1 : -1), say("a stranger", (joins(s, "c"), sendto(socket(AF_UNIX, SOCK_DGRAM, 0), "x", 1, 0, (void *)&to, len("d")))), close(s), say("nobody", send(c, "x", 1, 0)), say("not aimed now", send(c, "x", 1, 0)), say("listen", listen(c, 1)), close(c);
    // sequenced packets
    say("pair", socketpair(AF_UNIX, SOCK_SEQPACKET, 0, p)), send(p[0], "first", 5, 0), send(p[0], "second", 6, 0), n = take(p[1], fds, 0, 0, 0), n = take(p[1], fds, 0, 0, 0); struct iovec v2[2] = {{"two ", 4}, {"parts", 5}}; struct msghdr mm = {.msg_iov = v2, .msg_iovlen = 2}; say("pieces", sendmsg(p[0], &mm, 0)), say("cut", recv(p[1], big, 3, 0)), say("lost", recv(p[1], big, 3, MSG_DONTWAIT)), close(p[0]), say("the end", recv(p[1], big, 3, 0)), close(p[1]);
    // descriptors and credentials
    socketpair(AF_UNIX, SOCK_STREAM, 0, p), pipe(q), say("pass", pass(p[0], "fd", 2, q, 2, 0)), close(q[0]), close(q[1]), say("take", take(p[1], fds, -1, MSG_CMSG_CLOEXEC, 0)), say("works", write(fds[1], "through", 7)), say("read", read(fds[0], big, 99)), say("cloexec", fcntl(fds[0], F_GETFD)), close(fds[0]), close(fds[1]);
    write(p[0], "before", 6), pass(p[0], "with", 4, (int[]){1}, 1, 0), write(p[0], "after", 5), say("up to it", take(p[1], fds, -1, 0, 0)), close(fds[0]), say("then", take(p[1], fds, -1, 0, 0)), say("no room", (pass(p[0], "three", 5, (int[]){1, 1, 1}, 3, 0), take(p[1], fds, CMSG_LEN(8), 0, 0))), close(fds[0]), close(fds[1]), say("not looked at", (pass(p[0], "x", 1, (int[]){1}, 1, 0), read(p[1], big, 9))), say("bad one", pass(p[0], "x", 1, (int[]){99}, 1, 0)), say("too many", pass(p[0], "x", 1, fds, 254, 0)), say("nothing with it", pass(p[0], "", 0, (int[]){1}, 1, 0));
    n = 1, say("passcred", setsockopt(p[1], SOL_SOCKET, SO_PASSCRED, &n, 4)), write(p[0], "who", 3), say("take", take(p[1], fds, -1, 0, 0)), n = 0, setsockopt(p[1], SOL_SOCKET, SO_PASSCRED, &n, 4);
    // several pieces are one message, except in a stream
    for (int t = 0; t < 3; t++) { int q[2]; struct iovec o[3] = {{"one", 3}, {"", 0}, {"three", 5}}, in[2] = {{big, 2}, {big + 100, 50}}; socketpair(AF_UNIX, (int[]){SOCK_STREAM, SOCK_DGRAM, SOCK_SEQPACKET}[t], 0, q); say("writev", writev(q[0], o, 3)), say("writev", writev(q[0], o, 1)), say("nothing", writev(q[0], o + 1, 1)), say("readv", readv(q[1], in, 2)), printf("%.2s %.6s\n", big, big + 100), fcntl(q[1], F_SETFL, O_NONBLOCK), say("readv", readv(q[1], in, 2)), say("readv", readv(q[1], in, 2)), close(q[1]), signal(SIGPIPE, SIG_IGN), say("nobody", writev(q[0], o, 3)), close(q[0]); }
    // options and time limits
    printf("type %d domain %d protocol %d error %d\n", opt(p[0], SO_TYPE), opt(p[0], SO_DOMAIN), opt(p[0], SO_PROTOCOL), opt(p[0], SO_ERROR)), n = 10000, setsockopt(p[0], SOL_SOCKET, SO_SNDBUF, &n, 4), say("sndbuf", opt(p[0], SO_SNDBUF)); struct timeval tv = {0, 50000}; setsockopt(p[1], SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0), say("waits a while", read(p[1], big, 1)), clock_gettime(CLOCK_MONOTONIC, &t1); long ms = (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000; say("at least 50 ms", ms >= 49), say("unknown option", setsockopt(p[0], SOL_SOCKET, 9999, &n, 4)), say("unknown level", setsockopt(p[0], 77, 1, &n, 4)), close(p[0]), close(p[1]);
    say("not a socket", listen(1, 1)), say("no such family", socket(99, SOCK_STREAM, 0)), say("no such type", socket(AF_UNIX, 9, 0)), say("no such protocol", socket(AF_UNIX, SOCK_STREAM, 9)), say("bad flags", socket(AF_UNIX, SOCK_STREAM | 0x4000000, 0));
    // sockets that only hold each other, nested deeply, and a listening one with a connection nobody accepts
    for (int i = 0; i < 200; i++) { socketpair(AF_UNIX, SOCK_STREAM, 0, p); pass(p[0], "x", 1, p, 2, 0), pass(p[1], "y", 1, p, 2, 0); close(p[0]), close(p[1]); }
    int prev = -1; for (int i = 0; i < 3000; i++) { socketpair(AF_UNIX, SOCK_DGRAM, 0, p); if (prev >= 0) pass(p[0], "n", 1, &prev, 1, MSG_DONTWAIT), close(prev); close(p[0]), prev = p[1]; } close(prev), say("nested and gone", 0);
    s = socket(AF_UNIX, SOCK_STREAM, 0), binds(s, "@loop"), listen(s, 5), c = socket(AF_UNIX, SOCK_STREAM, 0), joins(c, "@loop"), pass(c, "l", 1, (int[]){s, c}, 2, 0), close(s), close(c); s = socket(AF_UNIX, SOCK_STREAM, 0); int free_ = -1; for (int i = 0; i < 50 && free_; i++) { free_ = binds(s, "@loop"); if (free_) usleep(10000), socketpair(AF_UNIX, SOCK_STREAM, 0, p), close(p[0]), close(p[1]); } say("its name is free", free_), close(s);
    // many at once: each pair moves its own bytes both ways, in pieces of all sizes, with now and then a descriptor
    int bad = 0; for (int w = 0; w < 8; w++) if (!fork()) {
        socketpair(AF_UNIX, w % 2 ? SOCK_STREAM : SOCK_SEQPACKET, 0, p); srand(w); int kid = fork(); int me = p[!kid], it = kid ? w : w + 50, its = kid ? w + 50 : w; close(p[!!kid]); fcntl(me, F_SETFL, O_NONBLOCK);
        unsigned long out = 0, in = 0, all = 4000000; char *buf = malloc(1 << 17); int wrong = 0, open_ = 1;
        while (in < all || out < all) { struct pollfd pf = {me, (in < all ? POLLIN : 0) | (out < all ? POLLOUT : 0), 0}; if (poll(&pf, 1, 5000) <= 0) { wrong = 1000; break; }
            if (pf.revents & POLLOUT && out < all) { unsigned long k = 1 + rand() % (rand() % 4 ? 3000 : 60000); if (k > all - out) k = all - out; for (unsigned long i = 0; i < k; i++) buf[i] = pat(out + i, it); int f1 = 1; long z = rand() % 50 ? send(me, buf, k, 0) : pass(me, buf, k, &f1, 1, 0); if (z > 0) out += z; else if (errno != EAGAIN) wrong++; }
            if (pf.revents & POLLIN) { struct iovec v = {buf, 1 << 17}; char cb[200]; struct msghdr m = {.msg_iov = &v, .msg_iovlen = 1, .msg_control = cb, .msg_controllen = 200}; long z = recvmsg(me, &m, 0); if (z == 0 && in < all) { wrong++; break; } for (long i = 0; i < z; i++) if ((unsigned char)buf[i] != pat(in + i, its)) { wrong++; break; } if (z > 0) in += z; for (struct cmsghdr *h = CMSG_FIRSTHDR(&m); h; h = CMSG_NXTHDR(&m, h)) close(*(int *)CMSG_DATA(h)); } }
        if (kid) { int x; waitpid(kid, &x, 0); if (x) wrong++; } _exit(!!wrong); }
    int x; while (wait(&x) > 0) if (x) bad++; say("many at once, wrong", bad);
    // a server that many talk to
    s = socket(AF_UNIX, SOCK_STREAM, 0), unlink("srv"), binds(s, "srv"), listen(s, 4); for (int w = 0; w < 6; w++) if (!fork()) { int wrong = 0; for (int i = 0; i < 300; i++) { int k = socket(AF_UNIX, SOCK_STREAM, 0); if (joins(k, "srv")) { wrong++; close(k); continue; } int m = w * 1000 + i, o = 0; write(k, &m, 4); if (recv(k, &o, 4, MSG_WAITALL) != 4 || o != m + 1) wrong++; close(k); } _exit(!!wrong); }
    for (int w = 0; w < 3; w++) if (!fork()) { for (;;) { int k = accept(s, 0, 0), m; if (k < 0) _exit(1); if (recv(k, &m, 4, MSG_WAITALL) == 4) { if (m == -1) _exit(0); m++; write(k, &m, 4); } close(k); } }
    bad = 0; for (int i = 0; i < 6; i++) if (wait(&x) > 0 && x) bad++; for (int w = 0; w < 3; w++) { int k = socket(AF_UNIX, SOCK_STREAM, 0), m = -1; joins(k, "srv"), write(k, &m, 4), read(k, &m, 1), close(k); } while (wait(&x) > 0) if (x) bad++; say("a busy server, wrong", bad);
    printf("counted bytes, wrong: %d\n", bytes(1, 4, 0));
    // Linux begins without its own network.
    struct ifreq lo = {.ifr_name = "lo"}; s = socket(AF_INET, SOCK_DGRAM, 0); ioctl(s, SIOCGIFFLAGS, &lo), lo.ifr_flags |= IFF_UP, ioctl(s, SIOCSIFFLAGS, &lo), close(s);
    within("two readers", two_readers), within("taken back", taken_back), within("to itself", to_itself), within("nowhere", go_nowhere), within("room again", room_again);
    tcdrain(1);
    return 0;
}
