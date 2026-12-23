// Bytes from one file to another without a trip through the program, and the calls about files that go with them.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/sendfile.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <utime.h>
static char big[1 << 20], back[1 << 20], small[9000];
static void say(const char *what, long r) { if (r < 0) printf("%s: %s\n", what, strerror(errno)); else printf("%s: %ld\n", what, r); }
static void at(const char *what, int f) { printf("%s: position %ld\n", what, (long)lseek(f, 0, SEEK_CUR)); }
static long range(int a, loff_t *x, int b, loff_t *y, size_t n, unsigned flags) { return syscall(SYS_copy_file_range, a, x, b, y, n, flags); }
static int file(const char *name, const char *text) { int f = open(name, O_CREAT | O_RDWR | O_TRUNC, 0644); write(f, text, strlen(text)), lseek(f, 0, 0); return f; }
static void show(const char *what, const char *name) { int f = open(name, O_RDONLY); long n = read(f, small, sizeof small - 1); small[n > 0 ? n : 0] = 0; printf("%s: %ld '%s'\n", what, n, small), close(f); }
static int same(const char *a, long n) { return !memcmp(a, big, n); }

static void sending(void) {
    int f = file("a", "0123456789abcdefghij"), g = file("b", ""), p[2], s[2]; off_t o = 5; struct stat st;
    say("sendfile", sendfile(g, f, 0, 7)), at("from", f), at("to", g), say("with an offset", sendfile(g, f, &o, 6)), printf("offset %ld\n", (long)o), at("from", f), at("to", g), show("b", "b");
    say("the rest", sendfile(g, f, 0, 1000)), say("at the end", sendfile(g, f, 0, 1000)), say("nothing", sendfile(g, f, 0, 0)), show("b", "b");
    o = -1, say("a negative offset", sendfile(g, f, &o, 5)), say("a bad pointer", sendfile(g, f, (void *)8, 5)), o = 3; int w = open("a", O_WRONLY), r = open("b", O_RDONLY), ap = open("b", O_WRONLY | O_APPEND), d = open(".", O_RDONLY);
    say("from one only written", sendfile(g, w, 0, 5)), say("to one only read", sendfile(r, f, 0, 5)), say("to one that appends", sendfile(ap, f, &o, 5)), say("from a directory", sendfile(g, d, 0, 5)), say("no such file", sendfile(g, 99, 0, 5)), say("nor this", sendfile(99, f, 0, 5));
    pipe(p), o = 0, say("to a pipe", sendfile(p[1], f, &o, 11)), printf("read %ld\n", (long)read(p[0], small, 99)), say("from a pipe", sendfile(g, p[0], 0, 5)), socketpair(AF_UNIX, SOCK_STREAM, 0, s), o = 2, say("to a socket", sendfile(s[0], f, &o, 11)), printf("read %ld %.3s\n", (long)read(s[1], small, 99), small), say("from a socket", sendfile(g, s[1], 0, 5));
    close(p[0]), signal(SIGPIPE, SIG_IGN), o = 0, say("to a broken pipe", sendfile(p[1], f, &o, 11)), close(p[1]); int v = open("/proc/version", O_RDONLY); ftruncate(g, 0), lseek(g, 0, 0), printf("from /proc: %d\n", sendfile(g, v, 0, 4000) > 10), fstat(g, &st), printf("has %d\n", st.st_size > 10), close(v);
    int z = open("/dev/zero", O_RDONLY), nul = open("/dev/null", O_WRONLY); o = 0, say("to /dev/null", sendfile(nul, f, &o, 99)), close(z), close(nul);
    // within one file
    f = file("c", "abcdefgh"), o = 0; int f2 = open("c", O_RDWR); lseek(f2, 4, 0), say("to itself", sendfile(f2, f, &o, 4)), show("c", "c"), close(f), close(f2), close(g), close(w), close(r), close(ap), close(d), close(s[0]), close(s[1]);
}

// A megabyte and a bit from odd places through a connection, while small writes come between.
static void streams(void) {
    struct ifreq lo = {"lo"}; int up = socket(AF_INET, SOCK_DGRAM, 0); lo.ifr_flags = IFF_UP, ioctl(up, SIOCSIFFLAGS, &lo), close(up);
    int f = open("big", O_CREAT | O_RDWR | O_TRUNC, 0644), l = socket(AF_INET, SOCK_STREAM, 0), one = 1; struct sockaddr_in a = {AF_INET, 0, {htonl(0x7f000001)}}; socklen_t n = sizeof a;
    for (long i = 0; i < sizeof big; i++) big[i] = i * 7 + i / 4096; write(f, big, sizeof big), bind(l, (void *)&a, n), listen(l, 1), getsockname(l, (void *)&a, &n);
    if (!fork()) { int s = socket(AF_INET, SOCK_STREAM, 0); connect(s, (void *)&a, n), setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, 4); off_t o = 0; long k = 0; srand(1);
        while (o < sizeof big) { write(s, "[", 1); long want = 1 + rand() % 150000, r = sendfile(s, f, &o, want); if (r <= 0) _exit(1); write(s, "]", 1), k++; } shutdown(s, SHUT_WR), read(s, back, 1), _exit(0); }
    int s = accept(l, 0, 0), x; long all = 0, bad = 0, r, marks = 0; static char got[1 << 21]; while ((r = read(s, got + all, sizeof got - all)) > 0) all += r;
    long i = 0, o = 0; srand(1); while (i < all) { if (got[i++] != '[') bad++; long want = 1 + rand() % 150000; if (want > sizeof big - o) want = sizeof big - o; if (memcmp(got + i, big + o, want)) bad++; i += want, o += want; if (got[i++] != ']') bad++; marks++; }
    printf("by TCP: %ld bytes, wrong %ld\n", o, bad), close(s), close(l), wait(&x), printf("child %d\n", x); pread(f, back, sizeof back, 0), printf("the file is as it was: %d\n", same(back, sizeof back)), close(f);
}

static void ranges(void) {
    int f = file("a", "0123456789"), g = file("b", "xxxxxxxxxxxxxxx"), x; loff_t p = 2, q = 5;
    say("range", range(f, 0, g, 0, 4, 0)), at("from", f), at("to", g), say("with places", range(f, &p, g, &q, 3, 0)), printf("places %ld %ld\n", (long)p, (long)q), show("b", "b"), at("from", f), at("to", g), say("past the end", range(f, 0, g, 0, 100, 0)), say("at the end", range(f, 0, g, 0, 100, 0)), show("b", "b");
    say("flags", range(f, 0, g, 0, 1, 1)), p = 0, q = 4, say("within itself", range(f, &p, f, &q, 4, 0)), show("a", "a"), p = 0, q = 2, say("over itself", range(f, &p, f, &q, 4, 0)), p = 0, q = 20, say("leaves a hole", range(f, &p, f, &q, 3, 0)), printf("size %ld\n", (long)lseek(f, 0, SEEK_END));
    int w = open("a", O_WRONLY), r = open("b", O_RDONLY), ap = open("b", O_RDWR | O_APPEND), d = open(".", O_RDONLY), t[2]; pipe(t); p = 0;
    say("from one only written", range(w, &p, g, 0, 4, 0)), say("to one only read", range(f, &p, r, 0, 4, 0)), say("to one that appends", range(f, &p, ap, 0, 4, 0)), say("a directory", range(d, 0, g, 0, 4, 0)), say("to a directory", range(f, &p, d, 0, 4, 0)), say("a pipe", range(f, &p, t[1], 0, 4, 0)), say("no file", range(98, 0, g, 0, 4, 0)), p = -5, say("a negative place", range(f, &p, g, 0, 4, 0)), p = 0, say("nothing", range(f, &p, g, 0, 0, 0));
    int v = open("/proc/version", O_RDONLY); say("from /proc", range(v, 0, g, 0, 4, 0)), close(v), mkdir("other", 0755), mount("none", "other", "tmpfs", 0, 0); x = open("other/y", O_CREAT | O_RDWR, 0644), p = 0, say("to another file system", range(f, &p, x, 0, 4, 0)), close(x), umount("other");
    int a = open("big", O_RDONLY), b = open("copy", O_CREAT | O_RDWR | O_TRUNC, 0644); long all = 0, n; while ((n = range(a, 0, b, 0, 300001, 0)) > 0) all += n; pread(b, back, sizeof back, 0), printf("a big one: %ld, right %d\n", all, same(back, all)), close(a), close(b), close(w), close(r), close(ap), close(d), close(f), close(g);
}

static void rest(void) {
    struct stat s; struct timeval t[2] = {{1000, 5}, {2000, 999999}}; struct utimbuf u = {3000, 4000}; int f = file("a", "x");
    say("utimes", utimes("a", t)), stat("a", &s), printf("%ld.%09ld %ld.%09ld\n", s.st_atim.tv_sec, s.st_atim.tv_nsec, s.st_mtim.tv_sec, s.st_mtim.tv_nsec), say("utime", syscall(SYS_utime, "a", &u)), stat("a", &s), printf("%ld.%09ld %ld.%09ld\n", s.st_atim.tv_sec, s.st_atim.tv_nsec, s.st_mtim.tv_sec, s.st_mtim.tv_nsec);
    say("the raw utimes", syscall(SYS_utimes, "a", t)), t[0].tv_usec = 1000000, say("too many microseconds", syscall(SYS_utimes, "a", t)), t[0].tv_usec = 1, say("futimesat", syscall(SYS_futimesat, AT_FDCWD, "a", t)), say("of an open one", syscall(SYS_futimesat, f, 0, t)), fstat(f, &s), printf("%ld.%09ld\n", s.st_atim.tv_sec, s.st_atim.tv_nsec), say("now", syscall(SYS_utime, "a", 0)), stat("a", &s), printf("recent %d\n", s.st_mtim.tv_sec > 100000), say("none", syscall(SYS_utime, "nothing", 0));
    symlink("a", "l"), say("fchmodat2", syscall(452, AT_FDCWD, "a", 0600, 0)), stat("a", &s), printf("%o\n", s.st_mode), say("of a link", syscall(452, AT_FDCWD, "l", 0644, AT_SYMLINK_NOFOLLOW)), say("by descriptor", syscall(452, f, "", 0640, AT_EMPTY_PATH)), fstat(f, &s), printf("%o\n", s.st_mode), say("bad flags", syscall(452, AT_FDCWD, "a", 0600, 1));
    int p[2], w = open("a", O_WRONLY); pipe(p); say("readahead", readahead(f, 0, 100000)), say("of one only written", readahead(w, 0, 10)), say("of a pipe", readahead(p[0], 0, 10)), say("sync_file_range", sync_file_range(f, 0, 0, 7)), say("bad flags", sync_file_range(f, 0, 0, 8)), say("of a pipe", sync_file_range(p[0], 0, 0, 7)), say("no file", sync_file_range(77, 0, 0, 7)), say("a negative place", sync_file_range(f, -1, 0, 7));
}

int main(void) {
    setvbuf(stdout, 0, _IOLBF, 0), mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0), mkdir("/copies", 0755), mount("none", "/copies", "tmpfs", 0, 0), chdir("/copies");
    sending(), streams(), ranges(), rest(), tcdrain(1);
    return 0;
}
