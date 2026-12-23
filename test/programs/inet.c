// Sockets of the internet, within one machine: every line must be the same as on Linux.
//   inet            what each call says, then streams
//   inet streams    only streams
//   inet hostile    streams that may break, for a kernel that makes up packets (net=hostile)
//   inet rough      only streams, for a kernel that loses packets on purpose (net=rough)
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { if (r < 0) printf("%s: %ld %s\n", what, r, strerror(errno)); else printf("%s: %ld \n", what, r); }
static struct sockaddr_storage ss; static socklen_t sl;
// "1.2.3.4" or "::1", and a port
static void *addr(const char *a, int port) {
    memset(&ss, 0, sizeof ss);
    struct sockaddr_in *f = (void *)&ss; struct sockaddr_in6 *x = (void *)&ss;
    if (strchr(a, ':')) x->sin6_family = AF_INET6, x->sin6_port = htons(port), inet_pton(AF_INET6, a, &x->sin6_addr), sl = sizeof *x;
    else f->sin_family = AF_INET, f->sin_port = htons(port), inet_pton(AF_INET, a, &f->sin_addr), sl = sizeof *f;
    return &ss;
}
static int port_of(void) { return ntohs(ss.ss_family == AF_INET6 ? ((struct sockaddr_in6 *)&ss)->sin6_port : ((struct sockaddr_in *)&ss)->sin_port); }
// ports that were given and not chosen differ from run to run
static const char *text(int hide) {
    static char t[2][90]; static int k; k ^= 1; char a[60] = "?";
    if (ss.ss_family == AF_INET6) inet_ntop(AF_INET6, &((struct sockaddr_in6 *)&ss)->sin6_addr, a, 60); else if (ss.ss_family == AF_INET) inet_ntop(AF_INET, &((struct sockaddr_in *)&ss)->sin_addr, a, 60);
    int p = port_of(); if (hide && p >= 32768 && p < 61000) sprintf(t[k], "%s some port, %d", a, sl); else sprintf(t[k], "%s port %d, %d", a, p, sl); return t[k];
}
static void here(const char *what, int s) { sl = sizeof ss, memset(&ss, 0, sizeof ss); if (getsockname(s, (void *)&ss, &sl)) say(what, -1); else printf("%s: here %s\n", what, text(1)); }
static void there(const char *what, int s) { sl = sizeof ss, memset(&ss, 0, sizeof ss); if (getpeername(s, (void *)&ss, &sl)) say(what, -1); else printf("%s: there %s\n", what, text(1)); }
static int binds(int s, const char *a, int p) { addr(a, p); return bind(s, (void *)&ss, sl); }
static int joins(int s, const char *a, int p) { addr(a, p); return connect(s, (void *)&ss, sl); }
static long sends(int s, const char *t, const char *a, int p) { addr(a, p); return sendto(s, t, strlen(t), 0, (void *)&ss, sl); }
static char buf[200000];
static void takes(const char *what, int s) { memset(buf, 0, 100), sl = sizeof ss, memset(&ss, 0, sizeof ss); long n = recvfrom(s, buf, sizeof buf, MSG_DONTWAIT, (void *)&ss, &sl); if (n < 0) say(what, n); else printf("%s: %ld '%.40s' from %s\n", what, n, buf, text(1)); }
static int opt(int s, int l, int o) { int v = -1; socklen_t n = 4; return getsockopt(s, l, o, &v, &n) ? -errno : v; }
static int sets(int s, int l, int o, int v) { return setsockopt(s, l, o, &v, 4); }
static void ready(const char *what, int s) { struct pollfd p = {s, POLLIN | POLLOUT | POLLRDHUP, 0}; poll(&p, 1, 0); printf("%s: ready %x\n", what, p.revents); }

static void lo(void) {
    int s = socket(AF_INET, SOCK_DGRAM, 0); struct ifreq r = {0}; strcpy(r.ifr_name, "lo");
    ioctl(s, SIOCGIFFLAGS, &r), r.ifr_flags |= IFF_UP, say("up", ioctl(s, SIOCSIFFLAGS, &r)), r.ifr_flags = 0, say("flags", ioctl(s, SIOCGIFFLAGS, &r)), printf("%x\n", r.ifr_flags);
    say("index", ioctl(s, SIOCGIFINDEX, &r)), printf("%d\n", r.ifr_ifindex), say("name", ioctl(s, SIOCGIFNAME, &r)), puts(r.ifr_name), say("mtu", ioctl(s, SIOCGIFMTU, &r)), printf("%d\n", r.ifr_mtu);
    say("address", ioctl(s, SIOCGIFADDR, &r)), puts(inet_ntoa(((struct sockaddr_in *)&r.ifr_addr)->sin_addr)), say("mask", ioctl(s, SIOCGIFNETMASK, &r)), puts(inet_ntoa(((struct sockaddr_in *)&r.ifr_addr)->sin_addr));
    say("kind", ioctl(s, SIOCGIFHWADDR, &r)), printf("%d\n", r.ifr_hwaddr.sa_family), strcpy(r.ifr_name, "none"), say("no such card", ioctl(s, SIOCGIFINDEX, &r)), close(s);
}

static void udp(void) {
    int a = socket(AF_INET, SOCK_DGRAM, 0), b = socket(AF_INET, SOCK_DGRAM, 0), c, d;
    here("new", a), there("new", a), ready("new", a), takes("nothing yet", a);
    say("bind", binds(a, "127.0.0.1", 5000)), here("bound", a), say("again", binds(a, "127.0.0.1", 5001)), say("taken", binds(b, "127.0.0.1", 5000)), say("taken for all", binds(b, "0.0.0.0", 5000)), say("another address", binds(b, "127.0.0.2", 5000)), here("bound", b);
    say("not ours", binds(socket(AF_INET, SOCK_DGRAM, 0), "9.9.9.9", 5000)), say("short", bind(socket(AF_INET, SOCK_DGRAM, 0), (void *)&ss, 8)), addr("::1", 3), say("wrong family", bind(socket(AF_INET, SOCK_DGRAM, 0), (void *)&ss, sl));
    say("send", sends(b, "hello", "127.0.0.1", 5000)), ready("came", a); int n; ioctl(a, FIONREAD, &n), say("waiting", n), takes("take", a), takes("no more", a), ready("empty", a);
    c = socket(AF_INET, SOCK_DGRAM, 0), say("without a name", sends(c, "x", "127.0.0.1", 5000)), here("got one", c), takes("take", a), say("to another of ours", sends(c, "x", "127.0.0.2", 5000)), takes("take", b);
    say("nobody named", send(c, "x", 1, 0)), say("port 0", sends(c, "x", "127.0.0.1", 0)), say("nowhere", sends(c, "x", "10.1.2.3", 9)), say("everyone", sends(c, "x", "255.255.255.255", 9)), say("empty", sends(c, "", "127.0.0.1", 5000)), ready("empty one", a), takes("empty one", a);
    say("to nobody", sends(c, "x", "127.0.0.1", 9)), say("no error", opt(c, SOL_SOCKET, SO_ERROR)), say("0.0.0.0 is here", sends(c, "z", "0.0.0.0", 5000)), takes("take", a);
    // joined
    say("join", joins(c, "127.0.0.1", 5000)), here("joined", c), there("joined", c), say("send", send(c, "joined", 6, 0)), takes("take", a), say("answer", sendto(a, "back", 4, 0, (void *)&ss, sl)), takes("answer", c), say("a stranger", sends(b, "who", "127.0.0.1", port_of())), takes("not heard", c), say("elsewhere", sends(c, "else", "127.0.0.2", 5000)), takes("take", b);
    say("join nobody", joins(c, "127.0.0.1", 9)), say("send", send(c, "x", 1, 0)), ready("refused", c), say("refused", send(c, "x", 1, 0)), say("then again", send(c, "x", 1, 0)), say("on reading", recv(c, buf, 9, MSG_DONTWAIT)), say("once", recv(c, buf, 9, MSG_DONTWAIT)), send(c, "x", 1, 0), say("asked for", opt(c, SOL_SOCKET, SO_ERROR)), say("gone", opt(c, SOL_SOCKET, SO_ERROR));
    ss.ss_family = AF_UNSPEC, say("part", connect(c, (void *)&ss, 16)), here("parted", c), there("parted", c), say("join far", joins(c, "10.0.0.1", 9));
    // long ones, and cut ones
    memset(buf, 'q', sizeof buf); addr("127.0.0.1", 5000), say("longest", sendto(c, buf, 65507, 0, (void *)&ss, sl)), say("longer", sendto(c, buf, 65508, 0, (void *)&ss, sl)), takes("longest", a), sends(c, "0123456789", "127.0.0.1", 5000), say("peek", recv(a, buf, 4, MSG_PEEK)), say("whole length", recv(a, buf, 4, MSG_PEEK | MSG_TRUNC)), say("cut", recv(a, buf, 4, 0)), say("the rest is lost", recv(a, buf, 4, MSG_DONTWAIT));
    // notes with a datagram
    say("tell address", sets(a, IPPROTO_IP, IP_PKTINFO, 1)), say("tell ttl", sets(a, IPPROTO_IP, IP_RECVTTL, 1)), say("tell class", sets(a, IPPROTO_IP, IP_RECVTOS, 1)), say("ttl", sets(c, IPPROTO_IP, IP_TTL, 7)), say("class", sets(c, IPPROTO_IP, IP_TOS, 16)), printf("%d %d\n", opt(c, IPPROTO_IP, IP_TTL), opt(c, IPPROTO_IP, IP_TOS)), sends(c, "notes", "127.0.0.1", 5000);
    for (int room = 200; room > 0; room -= 150) { char cb[200]; struct iovec v = {buf, 3}; struct msghdr m = {&ss, sizeof ss, &v, 1, cb, room}; memset(cb, 0, 200); say("recvmsg", recvmsg(a, &m, MSG_DONTWAIT)); printf("flags %x, name %d, notes %d\n", m.msg_flags, (int)m.msg_namelen, (int)m.msg_controllen); for (struct cmsghdr *h = CMSG_FIRSTHDR(&m); h; h = CMSG_NXTHDR(&m, h)) { printf("  %d %d %d:", h->cmsg_level, h->cmsg_type, (int)h->cmsg_len); for (int i = 0; i < (int)h->cmsg_len - 16; i++) printf(" %d", CMSG_DATA(h)[i]); puts(""); } sends(c, "n", "127.0.0.1", 5000); }
    takes("rest", a), say("ttl too big", sets(c, IPPROTO_IP, IP_TTL, 256)), say("ttl 0", sets(c, IPPROTO_IP, IP_TTL, 0)), say("unknown", sets(c, IPPROTO_IP, 9999, 0)), say("unknown level", sets(c, 77, 1, 0));
    // ending one direction
    say("shut unjoined", shutdown(c, SHUT_RD)), joins(c, "127.0.0.1", 5000), say("shut writing", shutdown(c, SHUT_WR)), signal(SIGPIPE, SIG_IGN), say("write", send(c, "x", 1, 0)), ready("half", c), say("shut reading", shutdown(c, SHUT_RD)), say("read", recv(c, buf, 9, 0)), ready("shut", c), close(c);
    say("listen", listen(a, 1)), say("accept", accept(a, 0, 0)), close(a), close(b);
    // sharing a port
    a = socket(AF_INET, SOCK_DGRAM, 0), b = socket(AF_INET, SOCK_DGRAM, 0), sets(a, SOL_SOCKET, SO_REUSEADDR, 1), say("first", binds(a, "0.0.0.0", 5002)), say("only one shares", binds(b, "127.0.0.1", 5002)), sets(b, SOL_SOCKET, SO_REUSEADDR, 1), say("both share", binds(b, "127.0.0.1", 5002)), c = socket(AF_INET, SOCK_DGRAM, 0), sends(c, "closer", "127.0.0.1", 5002), takes("for all", a), takes("closer", b), sends(c, "other", "127.0.0.3", 5002), takes("for all", a), takes("closer", b), close(a), close(b);
    int g[4], got[4] = {0}; for (int i = 0; i < 4; i++) g[i] = socket(AF_INET, SOCK_DGRAM, 0), sets(g[i], SOL_SOCKET, SO_REUSEPORT, 1), say("group", binds(g[i], "127.0.0.1", 5003)); for (int i = 0; i < 200; i++) { d = socket(AF_INET, SOCK_DGRAM, 0), sends(d, "g", "127.0.0.1", 5003), sends(d, "g", "127.0.0.1", 5003), close(d); int two = 0; for (int k = 0; k < 4; k++) { n = 0; while (recv(g[k], buf, 9, MSG_DONTWAIT) > 0) n++, got[k]++; if (n == 2) two++; } if (!two) puts("a flow was split"); } printf("shared by all: %d\n", got[0] > 20 && got[1] > 20 && got[2] > 20 && got[3] > 20); for (int i = 0; i < 4; i++) close(g[i]);
    // too many for the room there is
    a = socket(AF_INET, SOCK_DGRAM, 0), binds(a, "127.0.0.1", 5004), sets(a, SOL_SOCKET, SO_RCVBUF, 10000), say("room", opt(a, SOL_SOCKET, SO_RCVBUF)); int sent = 0; for (int i = 0; i < 500; i++) sent += sends(c, "0123456789", "127.0.0.1", 5004) == 10; n = 0; while (recv(a, buf, 99, MSG_DONTWAIT) == 10) n++; say("all sent", sent), say("some lost", n > 5 && n < 100), close(a);
    // waiting, with a limit and without
    a = socket(AF_INET, SOCK_DGRAM, 0), binds(a, "127.0.0.1", 5005); struct timeval tv = {0, 30000}; setsockopt(a, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv), say("waits a while", recv(a, buf, 9, 0)), tv.tv_usec = 0, setsockopt(a, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); if (!fork()) usleep(20000), sends(c, "late", "127.0.0.1", 5005), _exit(0); say("waits for it", recv(a, buf, 9, 0)), wait(0), close(a), close(c);
}

static void udp6(void) {
    int a = socket(AF_INET6, SOCK_DGRAM, 0), b = socket(AF_INET6, SOCK_DGRAM, 0), c = socket(AF_INET, SOCK_DGRAM, 0);
    here("new 6", a), say("only 6", opt(a, IPPROTO_IPV6, IPV6_V6ONLY)), say("bind", binds(a, "::", 5010)), here("bound", a), say("4 is taken as well", binds(c, "0.0.0.0", 5010)), say("too late", sets(a, IPPROTO_IPV6, IPV6_V6ONLY, 1));
    say("6 to 6", sends(b, "six", "::1", 5010)), takes("take", a), here("got one", b), say("4 to 6", sends(c, "four", "127.0.0.1", 5010)), takes("take", a), say("answer", sendto(a, "back", 4, 0, (void *)&ss, sl)), takes("answer", c), say("6 by 4", sends(b, "mapped", "::ffff:127.0.0.1", 5010)), takes("take", a);
    say("tell address", sets(a, IPPROTO_IPV6, IPV6_RECVPKTINFO, 1)), say("tell ttl", sets(a, IPPROTO_IPV6, IPV6_RECVHOPLIMIT, 1)), say("tell class", sets(a, IPPROTO_IPV6, IPV6_RECVTCLASS, 1)), sends(b, "n", "::1", 5010); char cb[200] = {0}; struct iovec v = {buf, 3}; struct msghdr m = {&ss, sizeof ss, &v, 1, cb, 200}; say("recvmsg", recvmsg(a, &m, MSG_DONTWAIT)), printf("flags %x, name %d, notes %d\n", m.msg_flags, (int)m.msg_namelen, (int)m.msg_controllen); for (struct cmsghdr *h = CMSG_FIRSTHDR(&m); h; h = CMSG_NXTHDR(&m, h)) { printf("  %d %d %d:", h->cmsg_level, h->cmsg_type, (int)h->cmsg_len); for (int i = 0; i < (int)h->cmsg_len - 16; i++) printf(" %d", CMSG_DATA(h)[i]); puts(""); }
    close(a), close(b), a = socket(AF_INET6, SOCK_DGRAM, 0), sets(a, IPPROTO_IPV6, IPV6_V6ONLY, 1), say("bind", binds(a, "::", 5011)), say("4 is free", binds(c, "0.0.0.0", 5011)), close(c), c = socket(AF_INET, SOCK_DGRAM, 0), say("4 is free", binds(c, "0.0.0.0", 5011)), sends(c, "4", "127.0.0.1", 5011), takes("not to 6", a), takes("to 4", c), say("join 4", joins(a, "::ffff:127.0.0.1", 5011)), say("join 6", joins(a, "::1", 5011)), here("joined", a), there("joined", a), close(a), close(c);
    a = socket(AF_INET6, SOCK_DGRAM, 0), say("join 4", joins(a, "::ffff:127.0.0.1", 5011)), here("joined", a), there("joined", a), say("4 on 4", opt(a, IPPROTO_IPV6, IPV6_UNICAST_HOPS)), close(a), say("6 option on 4", (c = socket(AF_INET, SOCK_DGRAM, 0), sets(c, IPPROTO_IPV6, IPV6_V6ONLY, 1))), say("short name", (addr("::1", 5), sendto(c, "x", 1, 0, (void *)&ss, 10))), say("6 on 4", (addr("::1", 5), sendto(c, "x", 1, 0, (void *)&ss, sl))), close(c);
}

static int tcp(int six) { return socket(six ? AF_INET6 : AF_INET, SOCK_STREAM, 0); }
static int serve(const char *a, int port, int most) { int s = tcp(!!strchr(a, ':')); sets(s, SOL_SOCKET, SO_REUSEADDR, 1); if (binds(s, a, port) || listen(s, most)) say("serve", -1); return s; }
// two ends of a connection
static void both(int l, int port, int e[2]) { e[0] = tcp(0); if (joins(e[0], "127.0.0.1", port)) say("join", -1); e[1] = accept(l, 0, 0); if (e[1] < 0) say("accept", -1); }
static int told(int s) { struct tcp_info i = {0}; socklen_t n = sizeof i; getsockopt(s, IPPROTO_TCP, TCP_INFO, &i, &n); return i.tcpi_state; }

static void calls(void) {
    int s = tcp(0), c = tcp(0), a, e[2], n; signal(SIGPIPE, SIG_IGN);
    here("new", s), ready("new", s), say("read", read(s, buf, 1)), say("write", write(s, "x", 1)), say("accept", accept(s, 0, 0)), say("shut", shutdown(s, SHUT_WR)), there("new", s), close(s), s = tcp(0);
    say("bind", binds(s, "127.0.0.1", 6000)), say("listen", listen(s, 5)), here("listens", s), ready("listens", s), say("is it", opt(s, SOL_SOCKET, SO_ACCEPTCONN)), say("read", read(s, buf, 1)), say("write", write(s, "x", 1)), say("join", joins(s, "127.0.0.1", 6000)), say("waiting", ioctl(s, FIONREAD, &n)), say("bind again", binds(s, "127.0.0.1", 6001)), say("listen again", listen(s, 3)), fcntl(s, F_SETFL, O_NONBLOCK), say("nobody yet", accept(s, 0, 0)), fcntl(s, F_SETFL, 0), printf("state %d\n", told(s));
    say("join", joins(c, "127.0.0.1", 6000)), here("joined", c), there("joined", c), ready("joined", c), ready("somebody", s), sl = sizeof ss, a = accept4(s, (void *)&ss, &sl, SOCK_CLOEXEC | SOCK_NONBLOCK), say("accepted", a >= 0), printf("from %s, flags %x %x\n", text(1), fcntl(a, F_GETFD), fcntl(a, F_GETFL)), here("accepted", a), there("accepted", a), say("join twice", joins(c, "127.0.0.1", 6000)), printf("states %d %d\n", told(c), told(a));
    say("nothing", read(a, buf, 9)), say("send", write(c, "hello world", 11)), ready("came", a), ioctl(a, FIONREAD, &n), say("waiting", n), say("a part", read(a, buf, 5)), printf("%.5s\n", buf), say("peek", recv(a, buf, 3, MSG_PEEK)), printf("%.3s\n", buf), say("the rest", read(a, buf, 100)), printf("%.6s\n", buf), say("nothing", read(a, buf, 9)), say("nothing to send", write(c, buf, 0)), takes("name of a sender", a), write(c, "ab", 2), takes("name of a sender", a), say("send with a name", sends(c, "zz", "127.0.0.1", 9)), say("read", read(a, buf, 9));
    if (!fork()) { write(a, "one", 3), usleep(20000), write(a, "two", 3), _exit(0); } say("wait for all", recv(c, buf, 6, MSG_WAITALL)), printf("%.6s\n", buf), wait(0);
    say("shut writing", shutdown(c, SHUT_WR)), say("write", write(c, "x", 1)), ready("half, here", c), ready("half, there", a), say("the end", read(a, buf, 9)), say("still", read(a, buf, 9)), printf("state %d\n", told(a)), say("back", write(a, "back", 4)), say("read", read(c, buf, 9)), close(a), say("the end", read(c, buf, 9)), ready("over", c), printf("state %d\n", told(c)), say("write", write(c, "x", 1)), there("over", c), say("shut", shutdown(c, SHUT_RDWR)), close(c);
    both(s, 6000, e), say("shut reading", shutdown(e[0], SHUT_RD)), ready("shut", e[0]), say("read", read(e[0], buf, 1)), say("write", write(e[0], "w", 1)), say("read", read(e[1], buf, 9)), ready("other", e[1]), shutdown(e[0], SHUT_WR), ready("both shut", e[0]), close(e[0]), close(e[1]);
    // broken off: bytes nobody read, or no wait at all
    both(s, 6000, e), write(e[0], "unread", 6), usleep(5000), close(e[1]), usleep(5000), ready("reset", e[0]), say("read", read(e[0], buf, 9)), say("then", read(e[0], buf, 9)), say("write", write(e[0], "x", 1)), printf("state %d\n", told(e[0])), close(e[0]);
    both(s, 6000, e), write(e[1], "before", 6), usleep(5000); struct linger li = {1, 0}; say("linger", setsockopt(e[1], SOL_SOCKET, SO_LINGER, &li, 8)), close(e[1]), usleep(5000), say("write", write(e[0], "x", 1)), say("read", read(e[0], buf, 9)), close(e[0]);
    both(s, 6000, e), close(e[1]), usleep(5000), say("one goes", write(e[0], "x", 1)), usleep(5000), say("next", write(e[0], "x", 1)), say("read", read(e[0], buf, 1)), close(e[0]);
    both(s, 6000, e), li.l_linger = 2, setsockopt(e[0], SOL_SOCKET, SO_LINGER, &li, 8), li = (struct linger){9, 9}, sl = 8, getsockopt(e[0], SOL_SOCKET, SO_LINGER, &li, &sl), printf("linger %d %d\n", li.l_onoff, li.l_linger), write(e[0], "last", 4), close(e[0]), say("read", read(e[1], buf, 9)), close(e[1]);
    // a program that ends doesn't wait for anybody, whatever it said about close: also not when both ends are its own, or it is killed
    for (int k = 0; k < 2; k++) { int x, go[2]; char w; pipe(go); struct timespec t0, t1; int pid = fork(); if (!pid) { close(go[0]), both(s, 6000, e), li = (struct linger){1, 5}, setsockopt(e[0], SOL_SOCKET, SO_LINGER, &li, 8), fcntl(e[0], F_SETFL, O_NONBLOCK); while (write(e[0], buf, sizeof buf) > 0); write(go[1], "", 1); if (k) pause(); _exit(7); } close(go[1]), read(go[0], &w, 1), clock_gettime(CLOCK_MONOTONIC, &t0); if (k) kill(pid, 9); waitpid(pid, &x, 0), clock_gettime(CLOCK_MONOTONIC, &t1), printf("ended %x, soon: %d\n", x, t1.tv_sec - t0.tv_sec < 3), close(go[0]); }
    // nobody there
    c = tcp(0), say("refused", joins(c, "127.0.0.1", 6999)), here("refused", c), ready("refused", c), say("no error left", opt(c, SOL_SOCKET, SO_ERROR)), say("once more", joins(c, "127.0.0.1", 6999)), say("now one is", joins(c, "127.0.0.1", 6000)), close(accept(s, 0, 0)), close(c), c = tcp(0), say("far away", joins(c, "10.0.0.1", 80)), say("wrong family", (addr("::1", 6000), connect(c, (void *)&ss, sl))), say("short", (addr("127.0.0.1", 6000), connect(c, (void *)&ss, 8)));
    // without waiting
    c = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0), say("begin", joins(c, "127.0.0.1", 6000)), ready("begun", c), say("ask", joins(c, "127.0.0.1", 6000)), say("ask again", joins(c, "127.0.0.1", 6000)), close(accept(s, 0, 0)), close(c), c = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0), say("begin", joins(c, "127.0.0.1", 6999)), usleep(5000), ready("failed", c), say("why", opt(c, SOL_SOCKET, SO_ERROR)), say("why, once", opt(c, SOL_SOCKET, SO_ERROR)), say("ask", joins(c, "127.0.0.1", 6999)), close(c), c = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0), joins(c, "127.0.0.1", 6999), usleep(5000), say("ask", joins(c, "127.0.0.1", 6999)), close(c);
    c = tcp(0), joins(c, "127.0.0.1", 6000), close(accept(s, 0, 0)), usleep(5000), ss.ss_family = AF_UNSPEC, say("part", connect(c, (void *)&ss, 16)), here("parted", c), there("parted", c), say("another", joins(c, "127.0.0.1", 6000)), close(accept(s, 0, 0)), close(c);
    // ports
    a = tcp(0), say("taken", binds(a, "127.0.0.1", 6000)), say("taken for all", binds(a, "0.0.0.0", 6000)), sets(a, SOL_SOCKET, SO_REUSEADDR, 1), say("still", binds(a, "127.0.0.1", 6000)), say("another address", binds(a, "127.0.0.2", 6000)), close(a);
    a = tcp(0), c = tcp(0), sets(a, SOL_SOCKET, SO_REUSEADDR, 1), sets(c, SOL_SOCKET, SO_REUSEADDR, 1), say("one", binds(a, "127.0.0.1", 6002)), say("two", binds(c, "127.0.0.1", 6002)), say("one listens", listen(a, 1)), say("two listens", listen(c, 1)), close(a), say("two listens", listen(c, 1)), close(c);
    a = serve("127.0.0.1", 6003, 5), both(a, 6003, e), close(a), a = tcp(0), say("in use", binds(a, "127.0.0.1", 6003)), sets(a, SOL_SOCKET, SO_REUSEADDR, 1), say("not in the way", binds(a, "127.0.0.1", 6003)), say("listen", listen(a, 5)), say("still joined", write(e[0], "x", 1)), close(e[1]), close(e[0]), close(a), a = serve("127.0.0.1", 6004, 5), both(a, 6004, e), close(e[1]), usleep(2000), close(e[0]), close(a), usleep(5000), a = tcp(0), say("rests", binds(a, "127.0.0.1", 6004)), sets(a, SOL_SOCKET, SO_REUSEADDR, 1), say("may", binds(a, "127.0.0.1", 6004)), close(a);
    a = tcp(0), say("listen without a name", listen(a, 1)), here("got one", a), sl = sizeof ss, getsockname(a, (void *)&ss, &sl), n = port_of(), c = tcp(0), say("join", joins(c, "127.0.0.1", n)), close(c), close(a), say("gone", joins(tcp(0), "127.0.0.1", n));
    c = tcp(0), binds(c, "127.0.0.1", 6005), say("from a port", joins(c, "127.0.0.1", 6000)), here("from a port", c), a = accept(s, 0, 0), there("sees it", a), n = tcp(0), sets(n, SOL_SOCKET, SO_REUSEADDR, 1), sets(c, SOL_SOCKET, SO_REUSEADDR, 1), say("same port", binds(n, "127.0.0.1", 6005)), say("same two sides", joins(n, "127.0.0.1", 6000)), close(n), close(a), close(c);
    c = tcp(0), binds(c, "127.0.0.1", 6006), say("to itself", joins(c, "127.0.0.1", 6006)), say("write", write(c, "me", 2)), say("read", read(c, buf, 9)), close(c);
    // no room for more
    a = serve("127.0.0.1", 6007, 1); int q[4], in = 0; for (int i = 0; i < 4; i++) { q[i] = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0), joins(q[i], "127.0.0.1", 6007); } usleep(10000); for (int i = 0; i < 4; i++) { struct pollfd p = {q[i], POLLOUT, 0}; in += poll(&p, 1, 0) == 1 && p.revents == POLLOUT; } say("got in", in); for (int i = 0; i < 4; i++) close(q[i]); close(a);
    // options
    c = tcp(0), say("nodelay", opt(c, IPPROTO_TCP, TCP_NODELAY)), sets(c, IPPROTO_TCP, TCP_NODELAY, 1), say("nodelay", opt(c, IPPROTO_TCP, TCP_NODELAY)), say("cork", sets(c, IPPROTO_TCP, TCP_CORK, 1)), say("idle", opt(c, IPPROTO_TCP, TCP_KEEPIDLE)), say("every", opt(c, IPPROTO_TCP, TCP_KEEPINTVL)), say("count", opt(c, IPPROTO_TCP, TCP_KEEPCNT)), say("set", sets(c, IPPROTO_TCP, TCP_KEEPIDLE, 5)), say("idle", opt(c, IPPROTO_TCP, TCP_KEEPIDLE)), say("too long", sets(c, IPPROTO_TCP, TCP_KEEPIDLE, 40000)), say("keep", sets(c, SOL_SOCKET, SO_KEEPALIVE, 1)), say("unknown", sets(c, IPPROTO_TCP, 999, 1)), say("of tcp on udp", sets(socket(AF_INET, SOCK_DGRAM, 0), IPPROTO_TCP, TCP_NODELAY, 1)), say("mss", opt(c, IPPROTO_TCP, TCP_MAXSEG)), close(c);
    both(s, 6000, e), say("mss is large", opt(e[0], IPPROTO_TCP, TCP_MAXSEG) > 16000), say("cork", sets(e[0], IPPROTO_TCP, TCP_CORK, 1)), write(e[0], "held ", 5), write(e[0], "back", 4), usleep(5000), say("not yet", recv(e[1], buf, 99, MSG_DONTWAIT)), sets(e[0], IPPROTO_TCP, TCP_CORK, 0), usleep(5000), say("now", recv(e[1], buf, 99, MSG_DONTWAIT)), send(e[0], "more ", 5, MSG_MORE), usleep(5000), say("not yet", recv(e[1], buf, 99, MSG_DONTWAIT)), write(e[0], "x", 1), usleep(5000), say("now", recv(e[1], buf, 99, MSG_DONTWAIT)), close(e[0]), close(e[1]);
    // the end of a stream when there is no room left for it
    a = tcp(0), sets(a, SOL_SOCKET, SO_REUSEADDR, 1), sets(a, SOL_SOCKET, SO_RCVBUF, 4000), binds(a, "127.0.0.1", 6008), listen(a, 1), both(a, 6008, e), fcntl(e[0], F_SETFL, O_NONBLOCK); long put = 0, got = 0, y; while ((y = write(e[0], buf, 700)) > 0) put += y; shutdown(e[0], SHUT_WR), usleep(5000); while ((y = read(e[1], buf, 300)) > 0) got += y; say("all of it, then the end", y == 0 && got == put), write(e[1], "ok", 2), usleep(5000), say("back", read(e[0], buf, 9)), close(e[0]), close(e[1]), close(a);
    // time limits
    both(s, 6000, e); struct timeval tv = {0, 30000}; setsockopt(e[0], SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv), say("waits a while", read(e[0], buf, 9)), setsockopt(e[0], SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); long all = 0, z; while ((z = write(e[0], buf, sizeof buf)) == sizeof buf) all += z; say("full in the end", z == -1 || z < (long)sizeof buf), ready("full", e[0]), z = write(e[0], "x", 1), say("still full", z); while ((z = recv(e[1], buf, sizeof buf, MSG_DONTWAIT)) > 0); usleep(10000), ready("room again", e[0]), close(e[0]), close(e[1]), close(s);
}

static void calls6(void) {
    int s = serve("::", 6010, 5), c = tcp(1), a; say("6 to 6", joins(c, "::1", 6010)), sl = sizeof ss, a = accept(s, (void *)&ss, &sl), printf("from %s\n", text(1)), here("accepted", a), write(c, "six", 3), say("read", read(a, buf, 9)), close(a), close(c);
    c = tcp(0), say("4 to 6", joins(c, "127.0.0.1", 6010)), sl = sizeof ss, a = accept(s, (void *)&ss, &sl), printf("from %s\n", text(1)), here("accepted", a), there("joined", c), write(a, "four", 4), say("read", read(c, buf, 9)), close(a), close(c), c = tcp(1), say("mapped", joins(c, "::ffff:127.0.0.1", 6010)), here("mapped", c), there("mapped", c), close(accept(s, 0, 0)), close(c), a = tcp(0), say("4 is taken", binds(a, "0.0.0.0", 6010)), close(a), close(s);
}

// ---- many bytes, both ways at once, in pieces of all sizes; every one checked
static inline unsigned char pat(unsigned long at, int k) { return at * 7 + at / 251 + k; }
static int hostile, patience = 3000;
static int stream(int s, int out_is, int in_is, unsigned long all, unsigned seed) {
    unsigned long out = 0, in = 0; int wrong = 0, ended = 0; char *b = malloc(1 << 18); srand(seed), fcntl(s, F_SETFL, O_NONBLOCK);
    while (!ended || out < all) {
        if (hostile && !--patience) return 0;
        struct pollfd p = {s, (ended ? 0 : POLLIN) | (out < all ? POLLOUT : 0), 0}; if (poll(&p, 1, hostile ? 300 : 60000) <= 0 && !hostile) { printf("stuck: out %lu in %lu of %lu\n", out, in, all); return 100; }
        if (p.revents & POLLOUT && out < all) { unsigned long k = 1 + rand() % (rand() % 3 ? 3000 : 200000); if (k > all - out) k = all - out; for (unsigned long i = 0; i < k; i++) b[i] = pat(out + i, out_is); long z = write(s, b, k); if (z > 0) out += z; else if (errno != EAGAIN) { printf("write: %s\n", strerror(errno)); return 101; } if (out == all) shutdown(s, SHUT_WR); }
        if (p.revents & (POLLIN | POLLHUP | POLLERR) && !ended) { long z = read(s, b, 1 + rand() % (1 << 18)); if (z == 0) ended = 1; else if (z < 0) { if (errno != EAGAIN) { printf("read: %s\n", strerror(errno)); return 102; } } else { for (long i = 0; i < z; i++) if ((unsigned char)b[i] != pat(in + i, in_is)) { wrong++; break; } in += z; } }
    }
    free(b); return wrong + (in != all);
}
static void bulk(const char *what, int pairs, unsigned long all) {
    int s = serve("127.0.0.1", 6020, 64), bad = 0, x;
    for (int i = 0; i < pairs; i++) { if (!fork()) { int c = tcp(0); if (joins(c, "127.0.0.1", 6020)) _exit(1); write(c, &i, 1); _exit(stream(c, i, i + 100, all, i)); } if (!fork()) { int a = accept(s, 0, 0); unsigned char k; read(a, &k, 1); _exit(stream(a, k + 100, k, all, k + 50)); } }
    while (wait(&x) > 0) if (x) bad++; printf("%s, wrong: %d\n", what, bad), close(s);
}
// short connections, one after the other and many at once
static void many(int who, int each) {
    int s = serve("127.0.0.1", 6021, 128), bad = 0, x, k[4];
    for (int i = 0; i < 4; i++) if (!(k[i] = fork())) for (;;) { int a = accept(s, 0, 0), v; if (a < 0) _exit(1); if (read(a, &v, 4) == 4) v = ~v, write(a, &v, 4); close(a); }
    int p[64]; for (int i = 0; i < who; i++) if (!(p[i] = fork())) { int w = 0; for (int j = 0; j < each; j++) { int c = tcp(0), v = i * 100000 + j, r = 0; if (joins(c, "127.0.0.1", 6021)) { if (w++ < 3) say("join", -1); } else { write(c, &v, 4); if (recv(c, &r, 4, MSG_WAITALL) != 4 || r != ~v) { if (w++ < 3) printf("wrong answer: %d %s\n", r, strerror(errno)); } } close(c); } _exit(!!w); }
    for (int i = 0; i < who; i++) waitpid(p[i], &x, 0), bad += !!x; for (int i = 0; i < 4; i++) kill(k[i], 9), waitpid(k[i], &x, 0); printf("short ones, wrong: %d\n", bad), close(s);
}

int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    say("no such type", socket(AF_INET, 9, 0)), say("wrong protocol", socket(AF_INET, SOCK_DGRAM, 6)), say("no pairs", socketpair(AF_INET, SOCK_DGRAM, 0, (int[2]){0}));
    puts("== a datagram before the card is up is no test: this turns it on"), lo();
    hostile = argc > 1 && !strcmp(argv[1], "hostile"); int rough = hostile || argc > 1 && !strcmp(argv[1], "rough"), only = rough || argc > 1 && !strcmp(argv[1], "streams");
    if (hostile) { alarm(20), signal(SIGPIPE, SIG_IGN); for (int i = 0; i < 12; i++) if (!fork()) { alarm(12); for (int k = 0; ; k++) { int p = 7000 + i * 100 + k % 100, x, s = serve("127.0.0.1", p, 8); if (!fork()) { alarm(3); int c = tcp(0); joins(c, "127.0.0.1", p); _exit(!!stream(c, 1, 2, 300000, k)); } if (!fork()) { alarm(3); int a = accept(s, 0, 0); _exit(!!stream(a, 2, 1, 300000, k + 9)); } close(s); while (wait(&x) > 0); } } while (wait(0) > 0); puts("hostile packets: still here"), tcdrain(1); return 0; }
    if (!only) puts("== udp"), udp(), puts("== udp over 6"), udp6(), puts("== tcp"), calls(), puts("== tcp over 6"), calls6();
    puts("== streams"), bulk("one stream", 1, rough ? 1000000 : 30000000), bulk("eight streams", 8, rough ? 500000 : 5000000), many(rough ? 8 : 16, rough ? 10 : 100);
    tcdrain(1);
    return 0;
}
