// Lists of sockets, as ss and lsof ask for them: netlink's SOCK_DIAG and the files in /proc/net. Prints the same on Linux.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>
struct head { uint32_t len; uint16_t type, flags; uint32_t seq, pid; };
struct id { uint16_t sport, dport; uint32_t src[4], dst[4], ifi, cookie[2]; };
struct ask { struct head h; uint8_t family, protocol, ext, pad; uint32_t states; struct id id; };
struct uask { struct head h; uint8_t family, protocol; uint16_t pad; uint32_t states, ino, show, cookie[2]; };
struct msg { uint8_t family, state, timer, retrans; struct id id; uint32_t expires, rqueue, wqueue, uid, inode; };
struct umsg { uint8_t family, type, state, pad; uint32_t ino, cookie[2]; };
struct attr { uint16_t len, type; };
static struct { const char *name; int fd; unsigned long ino; } made[40]; static int n, others, before;
static int note(const char *name, int fd) { struct stat s; fstat(fd, &s), made[n].name = name, made[n].fd = fd, made[n++].ino = s.st_ino; return fd; }
static const char *whose(unsigned long ino) { for (int i = 0; i < n; i++) if (made[i].ino == ino) return made[i].name; return 0; }
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static char lines[400][300]; static int count;
static void put(const char *l) { if (count < 400) strcpy(lines[count++], l); }
static int order(const void *a, const void *b) { return strcmp(a, b); }
static void show(const char *what) { qsort(lines, count, 300, order), printf("== %s: %d, strangers %d\n", what, count, others - before), before = others; for (int i = 0; i < count; i++) puts(lines[i]); count = 0; }
static void rest(char *l, struct attr *a, int left, int inet) { const char *l0 = l; // What the other side hasn't read counts otherwise in each kernel.
    for (; left >= 4 && a->len >= 4 && a->len <= left; left -= (a->len + 3) & ~3, a = (void *)((char *)a + ((a->len + 3) & ~3))) {
        unsigned char *d = (void *)(a + 1); int k = a->len - 4; l += strlen(l);
        if (inet) { if (a->type == 8) sprintf(l, ", shut %d", d[0]); else if (a->type == 4) sprintf(l, ", by %s", d[0] ? "somebody" : "nobody"); else if (a->type == 5) sprintf(l, ", tos %d", d[0]); else if (a->type == 1 || a->type == 7) sprintf(l, ", memory %d", k); else if (a->type == 2) sprintf(l, ", info of state %d%s", d[0], k >= 104 ? "" : ", short"); else if (a->type == 11) sprintf(l, ", only6 %d", d[0]); }
        else if (a->type == 0) sprintf(l, ", name %d %c%.*s", k, d[0] ? d[0] : '@', k - 1, d + 1); else if (a->type == 1) sprintf(l, ", a file %d", ((int *)d)[0] != 0); else if (a->type == 2) sprintf(l, ", with %s", whose(*(uint32_t *)d) ? whose(*(uint32_t *)d) : "a stranger"); else if (a->type == 3) sprintf(l, ", waiting %d", k / 4); else if (a->type == 4) sprintf(l, ", queues %d %s", ((int *)d)[0], strstr(l0, "type 2") ? "?" : !((int *)d)[1] ? "none" : strstr(l0, "listens") ? "room" : "some"); else if (a->type == 5) sprintf(l, ", memory %d", k); else if (a->type == 6) sprintf(l, ", shut %d", d[0]); else if (a->type == 7) sprintf(l, ", user %d", *(int *)d);
    }
}
// Sends one request and takes in all answers.
static int s; static int asks(void *m, int len, int inet, int all) {
    static char b[1 << 16]; int r, end = 0; if ((r = send(s, m, len, 0)) < 0) return say("send", r), 0;
    while (!end) { struct pollfd p = {s, POLLIN}; if (poll(&p, 1, 300) != 1) return puts("no answer"), 0; r = recv(s, b, sizeof b, 0); for (struct head *h = (void *)b; r >= 16 && h->len >= 16 && h->len <= r; r -= (h->len + 3) & ~3, h = (void *)((char *)h + ((h->len + 3) & ~3))) {
        char l[300] = "", x[60], y[60]; if (h->type == 3) { end = 1; break; } if (h->type == 2) { printf("answer: %s\n", strerror(-*(int *)(h + 1))); end = 1; break; }
        if (inet) { struct msg *a = (void *)(h + 1); const char *w = whose(a->inode); if (!w && all < 2) { others++; continue; } inet_ntop(a->family, a->id.src, x, 60), inet_ntop(a->family, a->id.dst, y, 60);
            sprintf(l, "%s: family %d, state %d, timer %d, %s %d to %s %d, device %d, queues %d %d, user %d", w ? w : "a stranger", a->family, a->state, a->timer, x, ntohs(a->id.sport), y, ntohs(a->id.dport) > 30000 ? 0 : ntohs(a->id.dport), a->id.ifi, a->rqueue, a->wqueue, a->uid); if (ntohs(a->id.sport) > 30000) strcpy(strstr(l, " to ") - 5, " 0"), sprintf(l + strlen(l), " to %s %d, queues %d %d", y, ntohs(a->id.dport), a->rqueue, a->wqueue); rest(l, (void *)(a + 1), h->len - 16 - sizeof *a, 1); }
        else { struct umsg *a = (void *)(h + 1); const char *w = whose(a->ino); if (!w) { others++; continue; } sprintf(l, "%s: type %d, state %d", w, a->type, a->state), rest(l, (void *)(a + 1), h->len - 16 - sizeof *a, 0); }
        put(l); if (!(h->flags & 2)) end = 1; } }
    return 1;
}
static void inet_(const char *what, int family, int protocol, unsigned states, int ext) { struct ask a = {{sizeof a, 20, 0x301, 1}, family, protocol, ext, 0, states}; if (asks(&a, sizeof a, 1, 1)) show(what); }
static void unix_(const char *what, unsigned states, unsigned what_all) { struct uask a = {{sizeof a, 20, 0x301, 1}, AF_UNIX, 0, 0, states, 0, what_all}; if (asks(&a, sizeof a, 0, 1)) show(what); }
static void file(const char *name) { // The columns that are the same everywhere, of our own sockets.
    char p[60], l[600], o[300]; sprintf(p, "/proc/net/%s", name); FILE *f = fopen(p, "r"); if (!f) { say(p, -1); return; } fgets(l, 600, f), printf("%s", l); int unixes = !strcmp(name, "unix");
    while (fgets(l, 600, f)) { unsigned long ino = 0; char a[50], b[50], q[50], t[50], r[50]; int st, uid, u; if (unixes) { char at[120] = ""; unsigned x, pr, fl, ty; if (sscanf(l, "%*s %x %x %x %x %x %lu %119s", &x, &pr, &fl, &ty, &st, &ino, at) < 6 || !whose(ino)) { others++; continue; } sprintf(o, "%s: %x %x %x %x %s", whose(ino), pr, fl, ty, st, at); }
        else { if (sscanf(l, " %*d: %49s %49s %x %49s %49s %49s %d %d %lu", a, b, &st, q, t, r, &uid, &u, &ino) < 9 || !whose(ino)) { others++; continue; } if (strtol(strchr(a, ':') + 1, 0, 16) > 30000) strcpy(strchr(a, ':'), ":any"); if (strtol(strchr(b, ':') + 1, 0, 16) > 30000) strcpy(strchr(b, ':'), ":any"); if (strncmp(t, "00", 2)) strcpy(t, "a timer"); sprintf(o, "%s: %s %s %02X %s %s %s %d", whose(ino), a, b, st, q, t, r, uid); }
        put(o); } fclose(f), show(p);
}
// Ubuntu's Linux keeps this in modules. tools/archive.sh takes them along from out/modules, if they are there.
static void modules(void) { static const char *m[] = {"inet_diag", "tcp_diag", "udp_diag", "raw_diag", "unix_diag"}; char p[60]; for (int i = 0; i < 5; i++) { sprintf(p, "/modules/%s.ko", m[i]); int f = open(p, O_RDONLY); if (f >= 0) syscall(313, f, "", 0), close(f); } }
int main(void) {
    setvbuf(stdout, 0, _IOLBF, 0), mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0), mkdir("/tmp", 0755); struct { char n[16]; short f; char pad[22]; } q = {"lo", 1}; int c = socket(AF_INET, SOCK_DGRAM, 0); ioctl(c, 0x8914, &q), close(c), modules(), usleep(20000);
    say("a socket for it", s = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, 4)), say("as datagrams", c = socket(AF_NETLINK, SOCK_DGRAM, 4)), close(c), say("no such family", socket(AF_NETLINK, SOCK_RAW, 31));
    int one = 1; struct sockaddr_in a = {AF_INET, htons(7001), {htonl(INADDR_LOOPBACK)}}; struct sockaddr_in6 a6 = {AF_INET6, htons(7002)}; char b[300] = "";
    int l = note("listens", socket(AF_INET, SOCK_STREAM, 0)); setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, 4), bind(l, (void *)&a, sizeof a), listen(l, 5); int l6 = note("listens on 6", socket(AF_INET6, SOCK_STREAM, 0)); setsockopt(l6, IPPROTO_IPV6, 26, &one, 4), bind(l6, (void *)&a6, sizeof a6), listen(l6, 7);
    int j = note("joined", socket(AF_INET, SOCK_STREAM, 0)); connect(j, (void *)&a, sizeof a); int t = note("taken", accept(l, 0, 0)); write(j, b, 100); int w = note("still waits", socket(AF_INET, SOCK_STREAM, 0)); connect(w, (void *)&a, sizeof a);
    int half = note("shut one side", socket(AF_INET, SOCK_STREAM, 0)); connect(half, (void *)&a, sizeof a), usleep(1000), close(accept(l, 0, 0)); int t2 = note("the other of it", accept(l, 0, 0)); shutdown(half, SHUT_WR); note("new", socket(AF_INET, SOCK_STREAM, 0));
    int u = note("datagrams", socket(AF_INET, SOCK_DGRAM, 0)); a.sin_port = htons(7003), bind(u, (void *)&a, sizeof a); int v = note("aimed", socket(AF_INET, SOCK_DGRAM, 0)); connect(v, (void *)&a, sizeof a); int u6 = note("datagrams on 6", socket(AF_INET6, SOCK_DGRAM, 0)); a6.sin6_port = htons(7004), bind(u6, (void *)&a6, sizeof a6); note("new datagrams", socket(AF_INET, SOCK_DGRAM, 0));
    struct sockaddr_un p = {AF_UNIX, "/tmp/here"}, h = {AF_UNIX, "\0hidden"}; int x = note("unix listens", socket(AF_UNIX, SOCK_STREAM, 0)); bind(x, (void *)&p, 2 + 10), listen(x, 9); int y = note("unix joined", socket(AF_UNIX, SOCK_STREAM, 0)); connect(y, (void *)&p, 2 + 10); int z = note("unix taken", accept(x, 0, 0)); write(y, b, 50); int k = note("unix waits", socket(AF_UNIX, SOCK_STREAM, 0)); connect(k, (void *)&p, 2 + 10);
    int d = note("unix datagrams", socket(AF_UNIX, SOCK_DGRAM, 0)); bind(d, (void *)&h, 2 + 7); int e = note("unix aimed", socket(AF_UNIX, SOCK_DGRAM, 0)); connect(e, (void *)&h, 2 + 7), write(e, b, 20); int pair[2]; socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pair), note("left", pair[0]), note("right", pair[1]), shutdown(pair[0], SHUT_WR); note("unix new", socket(AF_UNIX, SOCK_STREAM, 0)); usleep(100000);
    inet_("tcp, all", AF_INET, IPPROTO_TCP, ~0u, 0), inet_("tcp, listening", AF_INET, IPPROTO_TCP, 1 << 10, 0), inet_("tcp, open", AF_INET, IPPROTO_TCP, 1 << 1, 0), inet_("tcp, everything told", AF_INET, IPPROTO_TCP, 1 << 1 | 1 << 10, 0xff), inet_("tcp on 6", AF_INET6, IPPROTO_TCP, ~0u, 0x40), inet_("udp", AF_INET, IPPROTO_UDP, ~0u, 0), inet_("udp on 6", AF_INET6, IPPROTO_UDP, ~0u, 0), inet_("raw", AF_INET, IPPROTO_RAW, ~0u, 0), inet_("no such protocol", AF_INET, 77, ~0u, 0), inet_("no such family", 99, IPPROTO_TCP, ~0u, 0);
    unix_("unix, all", ~0u, 0x7d), unix_("unix, listening", 1 << 10, 0x1), unix_("unix, joined", 1 << 1, 0), unix_("unix, a file", 1 << 10, 2);
    struct ask q1 = {{sizeof q1, 20, 0x301, 1}, AF_INET, IPPROTO_TCP, 0, 0, ~0u}; q1.id.sport = htons(7001); if (asks(&q1, sizeof q1, 1, 1)) show("from one port"); q1.id.sport = 0, q1.id.dport = htons(7001); if (asks(&q1, sizeof q1, 1, 1)) show("to one port");
    struct ask one_ = {{sizeof one_, 20, 1, 1}, AF_INET, IPPROTO_TCP, 0, 0, ~0u}; one_.id.sport = htons(7001), one_.id.src[0] = htonl(INADDR_LOOPBACK), one_.id.cookie[0] = one_.id.cookie[1] = ~0u; if (asks(&one_, sizeof one_, 1, 1)) show("just the one"); one_.id.sport = htons(9), asks(&one_, sizeof one_, 1, 1); one_.h.len = 20, asks(&one_, 20, 1, 1); struct uask u1 = {{sizeof u1, 20, 1, 1}, AF_UNIX, 0, 0, ~0u, made[12].ino, 0x15, {~0u, ~0u}}; if (asks(&u1, sizeof u1, 0, 1)) show("one of unix"); u1.ino = 99999999, asks(&u1, sizeof u1, 0, 1); q1.h.type = 99, asks(&q1, sizeof q1, 1, 1);
    struct stat st; char to[60] = ""; readlink("/proc/net", to, 59), printf("/proc/net leads to %s\n", to), file("tcp"), file("tcp6"), file("udp"), file("udp6"), file("raw"), file("unix");
    // Closed by us first: it rests for a while, and belongs to nobody.
    close(j), usleep(1000), close(t), usleep(20000); struct ask r1 = {{sizeof r1, 20, 0x301, 1}, AF_INET, IPPROTO_TCP, 0, 0, 1 << 6}; if (asks(&r1, sizeof r1, 1, 2)) for (int i = 0; i < count; i++) if (strstr(lines[i], "timer 3")) { printf("resting: %d\n", count > 0); break; } count = 0;
    setegid(5), seteuid(5); inet_("as a user", AF_INET, IPPROTO_TCP, 1 << 10, 0); seteuid(0); 
    // The card a socket is tied to.
    setuid(0); { char d_[20]; socklen_t k_; int i_, s4 = socket(AF_INET, SOCK_STREAM, 0), su = socket(AF_UNIX, SOCK_STREAM, 0); for (int i = 0; i < 2; i++) { int f = i ? su : s4; puts(i ? "a unix socket" : "a socket");
        #define CARD(what) k_ = 16, memset(d_, 'x', 20), say(what, getsockopt(f, SOL_SOCKET, 25, d_, &k_)), printf("  %d bytes, %.*s\n", k_, k_ > 16 ? 0 : k_, d_)
        CARD("not tied"); say("tie it", setsockopt(f, SOL_SOCKET, 25, "lo", 3)); CARD("tied"); k_ = 4, i_ = 9, say("by number", getsockopt(f, SOL_SOCKET, 62, &i_, &k_)), printf("  %d\n", i_); k_ = 3, say("no room", getsockopt(f, SOL_SOCKET, 25, d_, &k_)); say("no such card", setsockopt(f, SOL_SOCKET, 25, "none0", 6)); say("without the zero", setsockopt(f, SOL_SOCKET, 25, "lo", 2)); CARD("still"); say("let go", setsockopt(f, SOL_SOCKET, 25, "", 0)); CARD("let go"); i_ = 1, say("by number", setsockopt(f, SOL_SOCKET, 62, &i_, 4)); CARD("tied"); i_ = 77, say("no such number", setsockopt(f, SOL_SOCKET, 62, &i_, 4)), i_ = -5, say("below zero", setsockopt(f, SOL_SOCKET, 62, &i_, 4)); seteuid(5), say("a user can't let go", setsockopt(f, SOL_SOCKET, 25, "", 1)), seteuid(0); say("nor from nowhere", setsockopt(f, SOL_SOCKET, 25, (void *)8, 3)); } int uf; seteuid(5), uf = socket(AF_INET, SOCK_STREAM, 0), say("a user ties its own", setsockopt(uf, SOL_SOCKET, 25, "lo", 3)), say("but only once", setsockopt(uf, SOL_SOCKET, 25, "lo", 3)), seteuid(0); }
    // What a descriptor's link says and what stat says about it is the same, also through the link.
    setuid(0); struct { const char *n; int f; } kinds[] = {{"a socket", l}, {"a unix socket", x}, {"a pipe", 0}, {"an event", eventfd(0, 0)}}; pipe(pair), kinds[2].f = pair[0]; for (int i = 0; i < 4; i++) { struct stat a_, b_, c_; struct { uint32_t mask, bs; uint64_t at; uint32_t nl, uid, gid; uint16_t mode, sp; uint64_t ino, size; char r[200]; } sx = {0}; char link[60], t_[60] = "", want[60]; sprintf(link, "/proc/self/fd/%d", kinds[i].f), readlink(link, t_, 59), fstat(kinds[i].f, &a_); long r = stat(link, &b_), q_ = lstat(link, &c_), sr = syscall(332, kinds[i].f, "", 0x1000, 0xfff, &sx); sprintf(want, "%s:[%lu]", i == 2 ? "pipe" : "socket", (long)a_.st_ino); printf("%s: the link %s, through it %ld, the same %d, type %o, the link itself %o, statx %ld, the same %d\n", kinds[i].n, i == 3 ? t_ : strcmp(t_, want) ? t_ : "says its number", r, a_.st_ino == b_.st_ino && a_.st_mode == b_.st_mode && a_.st_dev == b_.st_dev, a_.st_mode & S_IFMT, c_.st_mode, sr, sx.ino == a_.st_ino && sx.mode == (uint16_t)a_.st_mode); }
    char w1[60], w2[60]; int more[2]; pipe(more), fstat(pair[0], &st); unsigned long i1 = st.st_ino; fstat(pair[1], &st), printf("both ends have one number %d", i1 == st.st_ino), fstat(more[0], &st), printf(", two pipes two %d\n", i1 != st.st_ino);
    puts("done"), tcdrain(1); return 0;
}
