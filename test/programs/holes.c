// Calls whose memory ends in the middle: at a page, a few bytes before it, and at the borders where kernels change from one
// block, chunk or part of a tree to the next. Whatever a call says went through must have gone through, and never more
// than there was. Works in the directory it is given, or in /tmp. Prints the same on Linux.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/sysinfo.h>
#include <sys/syscall.h>
#include <sys/timerfd.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#define P 4096l
#define EDGE 256
static unsigned char *from, *into, *seen; static char name[200], other[200];
static unsigned char byte(long i) { return (i * 2654435761u) >> 13; }
static unsigned char *ends(int how) { unsigned char *m = mmap(0, (EDGE + 40) * P, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); for (long i = 0; how && i < EDGE * P; i++) m[i] = byte(i); munmap(m + EDGE * P, 40 * P); return m; }
static const int pages[] = {0, 1, 2, 8, 15, 16, 17, 32, 63, 64, 65, 127, 128, 129, 192, 200}, more[] = {0, 1, 100, 2048, 4095};
enum { WRITE, PWRITE, WRITEV, PIECES, SENDMSG, WAYS };
static long give(int f, int way, unsigned char *at, long n, long place) {
    struct iovec v[40]; int c = 0; long there = from + EDGE * P - at;
    if (way == WRITE) return write(f, at, n);
    if (way == PWRITE) return pwrite(f, at, n, place);
    if (way == WRITEV) return v[0] = (struct iovec){at, there / 3}, v[1] = (struct iovec){at + there / 3, n - there / 3}, writev(f, v, 2);
    for (long d = 0; d < n && c < 40; c++) { long k = n / 37 + 1; if (k > n - d) k = n - d; v[c] = (struct iovec){at + d, k}, d += k; }
    if (way == PIECES) return writev(f, v, c);
    struct msghdr m = {.msg_iov = v, .msg_iovlen = c}; return sendmsg(f, &m, MSG_DONTWAIT | MSG_NOSIGNAL);
}
static long take(int f, int way, unsigned char *at, long n, long place) {
    struct iovec v[40]; int c = 0; long there = into + EDGE * P - at;
    if (way == WRITE) return read(f, at, n);
    if (way == PWRITE) return pread(f, at, n, place);
    if (way == WRITEV) return v[0] = (struct iovec){at, there / 3}, v[1] = (struct iovec){at + there / 3, n - there / 3}, readv(f, v, 2);
    for (long d = 0; d < n && c < 40; c++) { long k = n / 37 + 1; if (k > n - d) k = n - d; v[c] = (struct iovec){at + d, k}, d += k; }
    if (way == PIECES) return readv(f, v, c);
    struct msghdr m = {.msg_iov = v, .msg_iovlen = c}; return recvmsg(f, &m, MSG_DONTWAIT);
}
static long drain(int f, long most) { long n = 0, r; while (n < most && (r = read(f, seen + n, most - n)) > 0) n += r; return n; }
static void nowait(int f) { fcntl(f, F_SETFL, fcntl(f, F_GETFL) | O_NONBLOCK); }
// What went in at one end comes out at the other. `whole` for those that take all or nothing.
static void both(const char *what, int in, int out, int ways, int whole) {
    int bad = 0, none = 0, some = 0;
    for (int way = 0; way < WAYS; way++) if (ways >> way & 1) for (int i = 0; i < 16; i++) for (int j = 0; j < 5; j++) {
        long there = pages[i] * P + more[j]; unsigned char *at = from + EDGE * P - there;
        long r = give(in, way, at, there + 20 * P, 0); if (r > there || (whole && r >= 0) || (r < 0 && errno != EFAULT && errno != EMSGSIZE && errno != EAGAIN)) bad++, printf("%s, way %d, %ld bytes: %ld %s\n", what, way, there, r, r < 0 ? strerror(errno) : "");
        if (r > 0) usleep(200); long n = drain(out, 2 << 20); if (n != (r > 0 ? r : 0) || memcmp(seen, at, n)) bad++, printf("%s, way %d, %ld bytes: %ld went in and %ld came out\n", what, way, there, r, n); r > 0 ? some++ : none++;
        // And the other way round: all there is goes in, and the place for it ends. What is lost then is Linux's to choose.
        long full = there + 3000 > 60000 ? 60000 : there + 3000; if (whole && full > 30000) full = 30000; long w = write(in, from, full); if (w <= 0) continue; usleep(200); at = into + EDGE * P - there; memset(at, 0, there); r = take(out, way, at, there + 20 * P, 0);
        if (r > there || (r > 0 && memcmp(at, from, r))) bad++, printf("%s, way %d, a place of %ld bytes: %ld came out\n", what, way, there, r); drain(out, 2 << 20);
    }
    printf("%s: wrong %d%s\n", what, bad, some && none ? "" : some ? ", always some" : ", always nothing");
}
static void file(const char *what, int flags) {
    static const long places[] = {0, 1, 5000, 63 * P, 64 * P, 64 * P - 1, 4032 * P, 4095 * P, 4096 * P, 262143 * P}; int bad = 0, f; struct stat st;
    for (int way = 0; way < SENDMSG; way++) for (int k = 0; k < 10; k++) { f = open(name, O_RDWR | O_CREAT | O_TRUNC | flags, 0600); if (k % 2) pwrite(f, "x", 1, 300000 * P);
        for (int i = 0; i < 16; i++) for (int j = 0; j < 5; j += 1 + (k > 2)) {
            long there = pages[i] * P + more[j]; unsigned char *at = from + EDGE * P - there; lseek(f, places[k], 0); long r = give(f, way, at, there + 20 * P, places[k]), place = places[k];
            if (flags & O_APPEND) fstat(f, &st), place = st.st_size - (r > 0 ? r : 0);
            if (r > there || (r < 0 && (errno != EFAULT || there > 0 && way < WRITEV && place % P == 0 && there >= P))) bad++, printf("%s, way %d, %ld bytes at %ld: %ld %s\n", what, way, there, place, r, r < 0 ? strerror(errno) : "");
            if (r > 0 && (pread(f, seen, r, place) != r || memcmp(seen, at, r))) bad++, printf("%s, way %d, %ld bytes at %ld: not what was written\n", what, way, there, place);
            // Reading into a place that ends.
            if (r <= 0) continue; at = into + EDGE * P - (there < 200 ? there : there - 200); long room = into + EDGE * P - at; memset(at, 0, room); lseek(f, place, 0); long g = take(f, way, at, r + 9 * P, place);
            if (g > room || (g > 0 && memcmp(at, from + EDGE * P - there, g < r ? g : r))) bad++, printf("%s, way %d, a place of %ld bytes at %ld: %ld\n", what, way, room, place, g);
        }
        fsync(f), close(f); }
    unlink(name), printf("%s: wrong %d\n", what, bad);
}
// Structures that would go across the end, at every place, and texts that have no end.
#define CROSS(what, size, ...) do { int bad = 0, no = 0; for (int k = 1; k <= (size); k += (size) > 200 ? 7 : 1) { unsigned char *at = into + EDGE * P - (size) + k; if (k == (size)) at = into + EDGE * P; memset(at, 0, into + EDGE * P - at); errno = 0; long r = (__VA_ARGS__); if (r >= 0) bad++; else if (errno != EFAULT) no = errno; } printf("%s: let through %d %s\n", what, bad, no ? strerror(no) : ""); } while (0)
static void cross(void) {
    int f = open(name, O_RDWR | O_CREAT, 0600), p[2], u[2], e = epoll_create1(0), t = timerfd_create(CLOCK_MONOTONIC, 0), m = open("/dev/ptmx", O_RDWR | O_NOCTTY), i = inotify_init1(IN_NONBLOCK); pipe(p), write(p[1], "abc", 3), socketpair(AF_UNIX, SOCK_STREAM, 0, u), write(u[1], "abc", 3); struct epoll_event ev = {EPOLLIN}; epoll_ctl(e, EPOLL_CTL_ADD, p[0], &ev);
    #define S(n, ...) syscall(SYS_##n, __VA_ARGS__)
    CROSS("fstat", 144, S(fstat, f, at)); CROSS("statfs", 120, S(fstatfs, f, at)); CROSS("uname", 390, S(uname, at)); CROSS("sysinfo", 112, S(sysinfo, at)); CROSS("getrusage", 144, S(getrusage, 0, at)); CROSS("clock_gettime", 16, S(clock_gettime, 1, at)); CROSS("getrlimit", 16, S(getrlimit, 7, at)); CROSS("nanosleep", 16, S(nanosleep, at, 0)); CROSS("clock_nanosleep", 16, S(clock_nanosleep, 1, 0, at, 0));
    CROSS("pipe", 8, S(pipe2, at, 0)); CROSS("poll", 8, S(poll, at, 1, 0)); CROSS("poll of 100", 800, (memset(at, 0xff, into + EDGE * P - at), S(poll, at, 100, 0))); long none[2] = {0}; CROSS("select", 8, S(select, 64, at, 0, 0, none)); CROSS("epoll_wait", 12, S(epoll_wait, e, at, 1, 0)); CROSS("epoll_ctl", 12, S(epoll_ctl, e, EPOLL_CTL_MOD, p[0], at)); CROSS("rt_sigaction, new", 32, S(rt_sigaction, SIGUSR1, at, 0, 8)); CROSS("rt_sigaction, old", 32, S(rt_sigaction, SIGUSR1, 0, at, 8)); CROSS("rt_sigprocmask", 8, S(rt_sigprocmask, 0, at, 0, 8)); CROSS("sigaltstack", 24, S(sigaltstack, 0, at));
    CROSS("getsockname", 2, (*(int *)seen = 2, S(getsockname, u[0], at, seen))); CROSS("getsockopt", 4, (*(int *)seen = 4, S(getsockopt, u[0], SOL_SOCKET, SO_TYPE, at, seen))); CROSS("its length", 4, S(getsockopt, u[0], SOL_SOCKET, SO_TYPE, seen, at)); CROSS("setsockopt", 4, S(setsockopt, u[0], SOL_SOCKET, SO_KEEPALIVE, at, 4)); CROSS("bind", 60, S(bind, u[0], at, 60)); CROSS("sendmsg", 56, S(sendmsg, u[0], at, 0)); CROSS("recvmsg", 56, S(recvmsg, u[0], at, MSG_DONTWAIT)); CROSS("writev", 32, S(writev, p[1], at, 2)); CROSS("readv", 32, S(readv, p[0], at, 2)); CROSS("sendto a name", 60, S(sendto, u[0], "x", 1, 0, at, 60));
    CROSS("FIONREAD", 4, ioctl(p[0], FIONREAD, at)); CROSS("FIONBIO", 4, ioctl(p[0], FIONBIO, at)); CROSS("TCGETS", 36, ioctl(m, 0x5401, at)); CROSS("TCSETS", 36, ioctl(m, 0x5402, at)); CROSS("TIOCGWINSZ", 8, ioctl(m, TIOCGWINSZ, at)); CROSS("TIOCSWINSZ", 8, ioctl(m, TIOCSWINSZ, at)); CROSS("TIOCGPTN", 4, ioctl(m, TIOCGPTN, at)); CROSS("SIOCGIFFLAGS", 40, ioctl(u[0], 0x8913, at)); CROSS("SIOCGIFCONF", 16, ioctl(u[0], 0x8912, at));
    CROSS("timerfd_settime", 32, S(timerfd_settime, t, 0, at, 0)); CROSS("timerfd_gettime", 32, S(timerfd_gettime, t, at)); CROSS("utimensat", 32, S(utimensat, f, 0, at, 0)); CROSS("fcntl lock", 32, S(fcntl, f, F_GETLK, at)); CROSS("statx", 256, S(statx, f, "", AT_EMPTY_PATH, 0x7ff, at)); CROSS("getgroups", 4, (S(setgroups, 1, "abcd"), S(getgroups, 1, at))); CROSS("getresuid", 4, S(getresuid, seen, seen + 4, at)); CROSS("prlimit", 16, S(prlimit64, 0, 7, 0, at)); CROSS("sched_getaffinity", 8, S(sched_getaffinity, 0, 8, at)); CROSS("futex time", 16, S(futex, seen, 0, *(int *)seen, at)); CROSS("clone3", 88, S(clone3, at, 88)); CROSS("times", 32, S(times, at)); CROSS("gettimeofday", 16, S(gettimeofday, at, 0));
    CROSS("open, no end", 50, (memset(at, 'a', into + EDGE * P - at), S(open, at, 0))); CROSS("mkdir, no end", 50, (memset(at, 'a', into + EDGE * P - at), S(mkdir, at, 0700))); CROSS("rename, no end", 50, (memset(at, 'a', into + EDGE * P - at), S(rename, name, at))); CROSS("execve, no end", 50, (memset(at, 'a', into + EDGE * P - at), S(execve, at, 0, 0))); CROSS("its arguments", 16, (memset(at, 0x40, into + EDGE * P - at), S(execve, name, at, 0))); CROSS("getcwd", 2, S(getcwd, at, 100)); symlink("abcdefgh", other); CROSS("readlink", 8, S(readlink, other, at, 100));
    int d = open("/", O_RDONLY | O_DIRECTORY); CROSS("getdents", 20, (lseek(d, 0, 0), S(getdents64, d, at, 1000))); inotify_add_watch(i, "/", IN_CREATE); for (int k = 0; k < 20; k++) close(open("/noise", O_CREAT | O_WRONLY, 0600)), unlink("/noise"); CROSS("inotify", 16, S(read, i, at, 1000));
    // What was asked for is still there.
    char b[9] = ""; printf("still in the pipe: %ld %s\n", (long)read(p[0], b, 9), b), printf("and in the socket: %ld\n", (long)read(u[0], b, 9)); unlink(name), unlink(other); for (int k = f; k < 100; k++) close(k);
}
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0), signal(SIGPIPE, SIG_IGN); const char *dir = argc > 1 ? argv[1] : "/tmp"; mkdir("/tmp", 0755), mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mkdir("/dev/pts", 0755), mount("pts", "/dev/pts", "devpts", 0, 0), snprintf(name, 200, "%s/hole", dir), snprintf(other, 200, "%s/link", dir);
    if (argc == 1) mount("t", "/tmp", "tmpfs", 0, 0);
    from = ends(1), into = ends(0), seen = mmap(0, 4 << 20, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); file("a file", 0), file("a file, always at the end", O_APPEND);
    if (argc > 1) { sync(); return 0; }
    int p[2], n; pipe(p), nowait(p[0]), nowait(p[1]), both("a pipe", p[1], p[0], 1 << WRITE | 1 << WRITEV | 1 << PIECES, 0), fcntl(p[1], F_SETPIPE_SZ, 1 << 20), both("a large pipe", p[1], p[0], 1 << WRITE | 1 << WRITEV | 1 << PIECES, 0);
    int kinds[] = {SOCK_STREAM, SOCK_DGRAM, SOCK_SEQPACKET}; const char *names[] = {"a unix stream", "unix datagrams", "unix records"}; for (int k = 0; k < 3; k++) socketpair(AF_UNIX, kinds[k] | SOCK_NONBLOCK, 0, p), both(names[k], p[0], p[1], 1 << WRITE | 1 << WRITEV | 1 << PIECES | 1 << SENDMSG, k);
    struct ifreq_ { char n[16]; short f; char pad[22]; } q = {"lo", 1}; int l = socket(AF_INET, SOCK_STREAM, 0); ioctl(l, 0x8914, &q); struct sockaddr_in a = {AF_INET, htons(7000), {htonl(INADDR_LOOPBACK)}}; bind(l, (void *)&a, sizeof a), listen(l, 1), p[0] = socket(AF_INET, SOCK_STREAM, 0), n = connect(p[0], (void *)&a, sizeof a), p[1] = accept(l, 0, 0), printf("joined %d\n", n), nowait(p[0]); struct timeval tv = {0, 3000}; setsockopt(p[1], SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv), both("tcp", p[0], p[1], 1 << WRITE | 1 << WRITEV | 1 << PIECES | 1 << SENDMSG, 0);
    p[0] = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0), p[1] = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0), bind(p[1], (void *)&a, sizeof a), connect(p[0], (void *)&a, sizeof a), both("udp", p[0], p[1], 1 << WRITE | 1 << WRITEV | 1 << SENDMSG, 1);
    cross(), puts("done"), tcdrain(1); return 0;
}
