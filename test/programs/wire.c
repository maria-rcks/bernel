// Two machines on one cable: each end is bernel or Linux, and either may serve. test/wire.sh runs it.
//   wire serve|ask|bother|pulled|narrow|forger|forged OWN-ADDRESS OTHER-ADDRESS [seconds of bulk, in tenths [longest packet]]
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <netpacket/packet.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static const char *own, *other; static int longest; static char buf[1 << 18];
static void say(const char *what, long r) { if (r < 0) printf("%s: %ld %s\n", what, r, strerror(errno)); else printf("%s: %ld \n", what, r); }
static struct sockaddr_in at(const char *a, int port) { struct sockaddr_in s = {AF_INET, htons(port)}; inet_pton(AF_INET, a, &s.sin_addr); return s; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static unsigned char pat(unsigned long i, int k) { return i * 7 + i / 251 + k; }
static void up(const char *card, const char *address) {
    int s = socket(AF_INET, SOCK_DGRAM, 0); struct ifreq r = {0}; strcpy(r.ifr_name, card);
    if (address) { *(struct sockaddr_in *)&r.ifr_addr = at(address, 0); if (ioctl(s, SIOCSIFADDR, &r)) say("address", -1); *(struct sockaddr_in *)&r.ifr_netmask = at("255.255.255.0", 0); if (ioctl(s, SIOCSIFNETMASK, &r)) say("mask", -1); }
    if (address && longest) { r.ifr_mtu = longest; if (ioctl(s, SIOCSIFMTU, &r)) say("mtu", -1); }
    ioctl(s, SIOCGIFFLAGS, &r), r.ifr_flags |= IFF_UP; if (ioctl(s, SIOCSIFFLAGS, &r)) say("up", -1); close(s);
}
static int joins(int port) { int s = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in a = at(other, port); if (connect(s, (void *)&a, sizeof a)) { close(s); return -1; } return s; }
static int listens(int port) { int s = socket(AF_INET, SOCK_STREAM, 0), one = 1; struct sockaddr_in a = at("0.0.0.0", port); setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, 4); if (bind(s, (void *)&a, sizeof a) || listen(s, 64)) say("listen", -1); return s; }
static int full(int s, void *p, long n) { char *b = p; while (n) { long z = read(s, b, n); if (z <= 0) return -1; b += z, n -= z; } return 0; }
// `n` bytes of a pattern out, and as many of another in, both at once
static int both(int s, unsigned long n, int out_is, int in_is, unsigned seed) {
    unsigned long out = 0, in = 0; char *b = malloc(1 << 17); srand(seed), fcntl(s, F_SETFL, O_NONBLOCK);
    while (out < n || in < n) {
        struct pollfd p = {s, (in < n ? POLLIN : 0) | (out < n ? POLLOUT : 0)}; if (poll(&p, 1, 30000) <= 0) { printf("stuck: out %lu in %lu of %lu\n", out, in, n); return 1; }
        if (p.revents & POLLOUT && out < n) { unsigned long k = 1 + rand() % (rand() % 3 ? 3000 : 100000); if (k > n - out) k = n - out; for (unsigned long i = 0; i < k; i++) b[i] = pat(out + i, out_is); long z = write(s, b, k); if (z > 0) out += z; else if (errno != EAGAIN) { say("write", -1); return 1; } }
        if (p.revents & (POLLIN | POLLHUP | POLLERR) && in < n) { long z = read(s, b, 1 << 17); if (z > 0) { for (long i = 0; i < z; i++) if ((unsigned char)b[i] != pat(in + i, in_is)) { printf("wrong byte at %lu\n", in + i); return 1; } in += z; } else if (z == 0 || errno != EAGAIN) { say("read", z); return 1; } }
    }
    fcntl(s, F_SETFL, 0), free(b); return 0;
}

static void serve(void) {
    setpgid(0, 0);
    // datagrams come back turned around
    int echo = fork(); if (!echo) { int s = socket(AF_INET, SOCK_DGRAM, 0); struct sockaddr_in a = at("0.0.0.0", 7000), from; socklen_t n; bind(s, (void *)&a, sizeof a); for (;;) { n = sizeof from; long z = recvfrom(s, buf, sizeof buf, 0, (void *)&from, &n); for (long i = 0; i < z / 2; i++) { char c = buf[i]; buf[i] = buf[z - 1 - i], buf[z - 1 - i] = c; } sendto(s, buf, z, 0, (void *)&from, n); } }
    // port 7001: both directions at once; 7002: a byte back; 7003: bytes in; 7004: bytes out
    int l[4]; for (int i = 0; i < 4; i++) l[i] = listens(7001 + i);
    int stop = listens(7009); signal(SIGCHLD, SIG_IGN);
    puts("serves");
    for (;;) {
        struct pollfd p[5]; for (int i = 0; i < 4; i++) p[i] = (struct pollfd){l[i], POLLIN}; p[4] = (struct pollfd){stop, POLLIN}; poll(p, 5, -1);
        if (p[4].revents) break;
        for (int i = 0; i < 4; i++) if (p[i].revents) { int s = accept(l[i], 0, 0), one = 1; if (s < 0) { say("accept", -1); continue; } if (!fork()) {
            setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, 4); unsigned h[2]; char c;
            if (i == 0) { if (full(s, h, 8) || both(s, h[0], h[1] + 1, h[1], h[1])) puts("WRONG: a stream at the server"); }
            if (i == 1) while (read(s, &c, 1) == 1) if (write(s, &c, 1) != 1) break;
            if (i == 2) while (read(s, buf, sizeof buf) > 0);
            if (i == 3) { signal(SIGPIPE, SIG_IGN); while (write(s, buf, 1 << 17) > 0); }
            _exit(0); } close(s); }
    }
    // A last packet that is lost has to be sent again, and a machine that stops at once doesn't. So the end waits until the other
    // side has it, and nobody here waits for the end of a stream that the other machine took with it.
    signal(SIGTERM, SIG_IGN), kill(0, SIGTERM), kill(echo, 9);
    int s = accept(stop, 0, 0); struct linger wait = {1, 30}; setsockopt(s, SOL_SOCKET, SO_LINGER, &wait, sizeof wait);
    double t = now(); close(s), printf("the end took %.1f s\nserved\n", now() - t);
}
// for a kernel that damages what it gets: as many tries as fit, whatever comes of them
static void bother(void) {
    signal(SIGPIPE, SIG_IGN); double t = now(); for (int i = 0; i < 6; i++) if (!fork()) { struct timeval tv = {0, 200000}; for (int k = 0; now() - t < 12; k++) { alarm(4); if (!fork()) { alarm(3); int s = i == 5 ? socket(AF_INET, SOCK_DGRAM, 0) : joins(7001 + i % 4); struct sockaddr_in a = at(other, 7000); setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); if (i == 5) for (int j = 0; j < 300; j++) sendto(s, buf, rand() % 1472, 0, (void *)&a, sizeof a), recv(s, buf, 1500, MSG_DONTWAIT); else { unsigned h[2] = {200000, 5}; write(s, h, 8), both(s, h[0], 5, 6, k); } _exit(0); } wait(0); } _exit(0); }
    while (wait(0) > 0); puts("wire: still here");
}
static void ask(double seconds) {
    int s = socket(AF_INET, SOCK_DGRAM, 0), x, bad = 0; struct sockaddr_in a = at(other, 7000); struct timeval tv = {1, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    int tries = 0; do sendto(s, "hello", 5, 0, (void *)&a, sizeof a); while (recv(s, buf, 99, 0) != 5 && ++tries < 30); if (tries == 30) { puts("WRONG: nobody there"); return; } usleep(100000); while (recv(s, buf, sizeof buf, MSG_DONTWAIT) > 0);
    connect(s, (void *)&a, sizeof a); int lost = 0, wrong = 0; static char sent[1500];
    for (int i = 0; i < (longest ? longest - 28 : 1472); i += 1 + i / 40) { for (int k = 0; k < i; k++) sent[k] = pat(k, i); if (send(s, sent, i, 0) != i) wrong++; long z = recv(s, buf, sizeof buf, 0); if (z < 0) { lost++; continue; } if (z != i) wrong++; for (long k = 0; k < z; k++) if (buf[k] != sent[z - 1 - k]) { wrong++; break; } }
    printf("datagrams, wrong: %d\n", wrong); if (lost) printf("(lost %d)\n", lost); close(s);
    // nobody has that port
    s = socket(AF_INET, SOCK_DGRAM, 0), a = at(other, 7999), connect(s, (void *)&a, sizeof a), setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv), send(s, "x", 1, 0), say("nobody there", recv(s, buf, 9, 0)), close(s), say("nobody listens", joins(7999));
    s = joins(7001); struct sockaddr_in me; socklen_t n = sizeof me; getsockname(s, (void *)&me, &n), printf("from %s\n", inet_ntoa(me.sin_addr)); unsigned h[2] = {seconds > 0 ? 20000000 : 1000000, 5}; write(s, h, 8), printf("a stream both ways, wrong: %d\n", both(s, h[0], 5, 6, 1)), close(s);
    for (int i = 0; i < 8; i++) if (!fork()) { unsigned g[2] = {h[0] / 8, 10 + i * 2}; int c = joins(7001); if (c < 0) say("join", -1), _exit(1); write(c, g, 8); _exit(both(c, g[0], g[1], g[1] + 1, i)); } while (wait(&x) > 0) bad += !!x; printf("eight of them, wrong: %d\n", bad);
    bad = 0; for (int i = 0; i < 4; i++) if (!fork()) { int w = 0; for (int k = 0; k < 50; k++) { char c = k, d; int t = joins(7002); if (t < 0 || write(t, &c, 1) != 1 || read(t, &d, 1) != 1 || c != d) w++; close(t); } _exit(w); } while (wait(&x) > 0) bad += WEXITSTATUS(x); printf("short ones, wrong: %d\n", bad);
    if (seconds > 0) {
        int one = 1; char c = 1; s = joins(7002), setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, 4); long k = 0; double t = now(); do { write(s, &c, 1); if (read(s, &c, 1) != 1) break; k++; } while (now() - t < seconds); printf("row there and back %.0f ns\n", (now() - t) / k * 1e9), close(s);
        for (int way = 0; way < 3; way++) { int up_[2]; pipe(up_); for (int i = 0; i < 4; i++) if (!fork()) { int s_ = joins(way == 0 ? 7002 : way == 1 ? 7003 : 7004), one_ = 1; setsockopt(s_, IPPROTO_TCP, TCP_NODELAY, &one_, 4); double t_ = now(), sum = 0; signal(SIGPIPE, SIG_IGN); do { if (way == 0) { write(s_, &c, 1); if (read(s_, &c, 1) != 1) break; sum++; } else { long z_ = way == 1 ? write(s_, buf, 1 << 17) : read(s_, buf, sizeof buf); if (z_ <= 0) break; sum += z_; } } while (now() - t_ < seconds); sum /= now() - t_; write(up_[1], &sum, 8); _exit(0); } double all_ = 0, one_; for (int i = 0; i < 4; i++) read(up_[0], &one_, 8), all_ += one_; while (wait(0) > 0); if (way == 0) printf("row four there and back %.0f ns\n", 1e9 / all_); else printf("row four %s %.0f MB/s\n", way == 1 ? "out" : "in", all_ / 1e6); close(up_[0]), close(up_[1]); }
        long all = 0, z; signal(SIGPIPE, SIG_IGN), s = joins(7003), t = now(); while (now() - t < seconds && (z = write(s, buf, 1 << 17)) > 0) all += z; printf("row out %.0f MB/s\n", all / (now() - t) / 1e6), close(s);
        all = 0, s = joins(7004), t = now(); while (now() - t < seconds && (z = read(s, buf, sizeof buf)) > 0) all += z; printf("row in %.0f MB/s\n", all / (now() - t) / 1e6), close(s);
    }
    // Until the other end has seen it: a machine that stops at once takes its last packets with it.
    s = joins(7009), read(s, buf, 1), close(s), puts("wire done"), fflush(stdout), sleep(3);
}
// Serve as well, but behind a router that passes on no packet over 1280 bytes: each longer one that comes is answered with a
// router's word about it. The bytes arrive all the same, so what counts is how long the ones after that are.
static unsigned sum(const unsigned char *b, int n) { unsigned s = 0; for (int i = 0; i < n; i += 2) s += b[i] << 8 | b[i + 1]; while (s >> 16) s = (s & 0xffff) + (s >> 16); return ~s & 0xffff; }
static void narrow(void) {
    if (fork()) return serve();
    int in = socket(AF_PACKET, SOCK_DGRAM, htons(0x0800)), out = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP); struct sockaddr_in to = at(other, 0); unsigned char p[2048], m[36]; if (in < 0 || out < 0) say("WRONG: router", -1);
    for (;;) { struct sockaddr_ll l; socklen_t k = sizeof l; long n = recvfrom(in, p, sizeof p, 0, (void *)&l, &k); if (n <= 1280 || l.sll_pkttype == PACKET_OUTGOING || p[9] != 6) continue; memset(m, 0, 8), m[0] = 3, m[1] = 4, m[6] = 1280 >> 8, m[7] = 1280 & 255, memcpy(m + 8, p, 28); unsigned s = sum(m, 36); m[2] = s >> 8, m[3] = s; sendto(out, m, 36, 0, (void *)&to, sizeof to); }
}
// Serve as well, and on port 7010 lie on request: four numbers say about which protocol and ports, and how long a packet may be. Then
// a router's word goes out about a packet that nobody complained of.
static void forger(void) {
    if (fork()) return serve();
    int in = socket(AF_INET, SOCK_DGRAM, 0), out = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP); struct sockaddr_in a = at("0.0.0.0", 7010), from, to = at(other, 0), me = at(own, 0); if (out < 0 || bind(in, (void *)&a, sizeof a)) say("WRONG: forger", -1);
    for (;;) {
        unsigned short w[4]; socklen_t n = sizeof from; if (recvfrom(in, w, 8, 0, (void *)&from, &n) != 8) continue;
        unsigned char m[36] = {3, 4, 0, 0, 0, 0, w[3] >> 8, w[3], 0x45, 0, 5, 220, 0, 0, 0x40, 0, 64, w[0]}; memcpy(m + 20, &to.sin_addr, 4), memcpy(m + 24, &me.sin_addr, 4);
        m[28] = w[1] >> 8, m[29] = w[1], m[30] = w[2] >> 8, m[31] = w[2], memcpy(m + 32, "\x12\x34\x56\x78", 4); unsigned s = sum(m, 36); m[2] = s >> 8, m[3] = s;
        sendto(out, m, 36, 0, (void *)&to, sizeof to), sendto(in, "said", 4, 0, (void *)&from, n);
    }
}
// The other end of that: how long a datagram may be, before and after each lie.
static int ours(int s) { struct sockaddr_in a; socklen_t n = sizeof a; getsockname(s, (void *)&a, &n); return ntohs(a.sin_port); }
static int fits(int s) { for (int n = 1472; n; n--) if (send(s, buf, n, 0) == n) return n; return 0; }
static void lies(int s, int protocol, int from, int port, int most, const char *what) {
    int c = socket(AF_INET, SOCK_DGRAM, 0), heard = 0; struct sockaddr_in a = at(other, 7010); struct timeval tv = {1, 0}; setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); unsigned short w[4] = {protocol, from, port, most};
    for (int i = 0; i < 30 && !heard; i++) sendto(c, w, 8, 0, (void *)&a, sizeof a), heard = recv(c, buf, 99, 0) == 4;
    close(c), usleep(200000), printf("%s: %d%s\n", what, fits(s), heard ? "" : ", and nobody lied");
}
static void forged(void) {
    int s = socket(AF_INET, SOCK_DGRAM, 0), t = -1; struct sockaddr_in a = at(other, 7000); double since = now(); while (t < 0 && now() - since < 60) t = joins(7002); if (t < 0) { puts("WRONG: nobody there"); return; }
    connect(s, (void *)&a, sizeof a), printf("at first: %d\n", fits(s));
    lies(s, IPPROTO_UDP, 9, 7000, 552, "about a port that isn't ours");
    lies(s, IPPROTO_TCP, ours(t), 7002, 552, "about a stream, at a guessed position");
    lies(s, IPPROTO_UDP, ours(s), 7000, 552, "about our datagrams");
    lies(s, IPPROTO_UDP, ours(s), 7000, 0, "once more, without a length");
    struct timeval tv = {1, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); while (recv(s, buf, sizeof buf, 0) > 0) ;
    int n = 0; for (int i = 0; i < 5 && n != 1200; i++) send(s, buf, 1200, 0), n = recv(s, buf, sizeof buf, 0); printf("1200 bytes come back: %d\n", n);
    close(t), s = joins(7009), read(s, buf, 1), close(s);
}
// The cable is pulled out and put back in the middle of a stream: the card says so, and the stream goes on.
static int runs(void) { int s = socket(AF_INET, SOCK_DGRAM, 0); struct ifreq r = {0}; strcpy(r.ifr_name, "eth0"), ioctl(s, SIOCGIFFLAGS, &r), close(s); return !!(r.ifr_flags & IFF_RUNNING); }
static void pulled(void) {
    double t = now(); while (!runs() && now() - t < 10) usleep(10000);
    int s = -1; while (s < 0 && now() - t < 60) s = joins(7001); if (s < 0) { puts("WRONG: nobody there"); return; }
    puts("a stream begins"); int is = -1, x, done = 0; t = now();
    pid_t p = fork(); if (!p) { int w = 0; unsigned h[2] = {30000000, 5}; /* long enough to be under way when the cable goes */ for (int i = 0; now() - t < 6 && !w; i++, h[0] = 300000) { int c = i ? joins(7001) : s; w = c < 0 || write(c, h, 8) != 8 || both(c, h[0], 5, 6, i); close(c); } _exit(w); }
    while (now() - t < 60 && !done) { int r = runs(); if (r != is) puts(r ? "cable in" : "cable out"); is = r; done = waitpid(p, &x, WNOHANG) == p; usleep(20000); }
    printf("a stream over that, wrong: %d\n", done ? WEXITSTATUS(x) : 99); s = joins(7009), read(s, buf, 1), close(s);
}
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0); if (argc < 4) return 2; own = argv[2], other = argv[3]; if (argc > 5) longest = atoi(argv[5]);
    if (strcmp(own, "-")) up("lo", 0), up("eth0", own);
    if (!strcmp(argv[1], "serve")) serve(); else if (!strcmp(argv[1], "narrow")) narrow(); else if (!strcmp(argv[1], "forger")) forger(); else if (!strcmp(argv[1], "forged")) forged(); else if (!strcmp(argv[1], "bother")) bother(); else if (!strcmp(argv[1], "pulled")) pulled(); else ask(argc > 4 ? atoi(argv[4]) / 10.0 : 0);
    tcdrain(1); return 0;
}
