// inotify: what a program hears of files and directories. Every line must be the same as on Linux.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { if (r < 0) printf("%s: %ld %s\n", what, r, strerror(errno)); else printf("%s: %ld \n", what, r); }
static int in; static char buf[1 << 16] __attribute__((aligned(8)));
static const char *names[] = {"access", "modify", "attrib", "close_write", "close_nowrite", "open", "moved_from", "moved_to", "create", "delete", "delete_self", "move_self", 0, "unmount", "overflow", "ignored"};
static unsigned first_cookie;
static void hear(const char *what) {
    printf("%s:", what); ssize_t n; int any = 0;
    while ((n = read(in, buf, sizeof buf)) > 0) for (char *p = buf; p < buf + n; ) { struct inotify_event *e = (void *)p; printf(" [%d", e->wd); for (int i = 0; i < 16; i++) if (e->mask >> i & 1) printf(" %s", names[i]); if (e->mask & IN_ISDIR) printf(" dir"); if (e->len) printf(" '%s' %u", e->name, e->len); if (e->cookie) { if (!first_cookie) first_cookie = e->cookie; printf(" tied %u", e->cookie - first_cookie); } printf("]"), p += sizeof *e + e->len, any = 1; }
    if (!any) printf(" nothing%s", errno == EAGAIN ? "" : strerror(errno)); puts("");
}
static void put(const char *p, const char *t) { int f = open(p, O_CREAT | O_WRONLY | O_TRUNC, 0644); write(f, t, strlen(t)), close(f); }

static void calls(void) {
    char t[300]; int d, f, g, w; struct stat s; in = inotify_init1(IN_NONBLOCK | IN_CLOEXEC); say("init", in >= 0), say("bad flags", inotify_init1(1)); mkdir("d", 0755);
    d = inotify_add_watch(in, "d", IN_ALL_EVENTS); say("watch", d), say("again", inotify_add_watch(in, "d", IN_ALL_EVENTS)), say("only new", inotify_add_watch(in, "d", IN_ALL_EVENTS | IN_MASK_CREATE)), say("nothing wanted", inotify_add_watch(in, "d", 0)), say("not there", inotify_add_watch(in, "nope", IN_OPEN)), say("not one", inotify_add_watch(0, "d", IN_OPEN)), hear("so far");
    put("d/a", "hello"), hear("made"), put("d/a", "again"), hear("cut and written"), f = open("d/a", O_RDWR), read(f, t, 3), read(f, t, 9), read(f, t, 9), hear("read"), write(f, "x", 1), write(f, "y", 1), pwrite(f, "z", 1, 0), hear("written"), ftruncate(f, 2), fchmod(f, 0600), fsync(f), hear("cut, rights"), g = dup(f), close(f), hear("a copy is left"), close(g), hear("closed");
    chmod("d/a", 0644), chown("d/a", 0, 0), truncate("d/a", 1), utimensat(AT_FDCWD, "d/a", 0, 0), stat("d/a", &s), access("d/a", R_OK), hear("attributes"); struct timespec ts[2] = {{5, 0}, {0, UTIME_OMIT}}; utimensat(AT_FDCWD, "d/a", ts, 0), ts[0].tv_nsec = UTIME_OMIT, ts[1].tv_nsec = 0, utimensat(AT_FDCWD, "d/a", ts, 0), hear("one time each");
    link("d/a", "d/b"), hear("linked"), symlink("a", "d/s"), hear("a link"), mkfifo("d/p", 0600), hear("a pipe"), mkdir("d/sub", 0755), hear("a directory"), put("d/sub/x", "1"), hear("in it"), unlink("d/sub/x"), rmdir("d/sub"), hear("gone"), unlink("d/s"), unlink("d/p"), hear("both gone"), open("d/nope", O_RDONLY), mkdir("d/a", 0755), unlink("d/nope"), hear("failed");
    rename("d/b", "d/c"), hear("renamed"), rename("d/c", "out"), hear("moved out"), rename("out", "d/in"), hear("moved in"), put("d/t", "t"), hear("another"), rename("d/t", "d/in"), hear("over it"), rename("d/in", "d/in"), hear("onto itself"), mkdir("d/m", 0755), rename("d/m", "d/n"), hear("a directory moved"), rmdir("d/n"), hear("gone");
    DIR *l = opendir("d"); while (readdir(l)); closedir(l), hear("listed"), chmod("d", 0700), hear("its own rights"), f = open("d/a", O_PATH), close(f), hear("only a place");
    // a file of its own, and both at once
    w = inotify_add_watch(in, "d/a", IN_ALL_EVENTS), say("a file", w), put("d/a", "both"), hear("both hear"), rename("d/a", "d/z"), hear("moved"), link("d/z", "d/y"), unlink("d/z"), hear("one name less"), f = open("d/y", O_RDONLY), unlink("d/y"), hear("no name, still open"), close(f), hear("gone"), say("remove what is gone", inotify_rm_watch(in, w));
    // changing what is wanted
    say("only making", inotify_add_watch(in, "d", IN_CREATE)), put("d/q", "1"), hear("made"), say("and deleting", inotify_add_watch(in, "d", IN_DELETE | IN_MASK_ADD)), put("d/r", "1"), unlink("d/r"), hear("both"), say("remove", inotify_rm_watch(in, d)), hear("removed"), say("twice", inotify_rm_watch(in, d)), put("d/q", "2"), hear("quiet"), say("a new number", inotify_add_watch(in, "d", IN_OPEN | IN_ONESHOT)), put("d/q", "2"), put("d/q", "3"), hear("once"), say("not a directory", inotify_add_watch(in, "d/q", IN_OPEN | IN_ONLYDIR)), symlink("q", "d/l"), w = inotify_add_watch(in, "d/l", IN_ATTRIB | IN_DELETE_SELF | IN_DONT_FOLLOW), unlink("d/l"), hear("the link itself");
    // reading
    w = inotify_add_watch(in, "d", IN_CREATE | IN_DELETE), say("nothing", read(in, buf, 99)); struct pollfd p = {in, POLLIN}; say("poll", poll(&p, 1, 0)), put("d/a name of some length", "1"), unlink("d/a name of some length"), say("poll", poll(&p, 1, 0)); int n; ioctl(in, FIONREAD, &n), say("waiting", n), say("too small", read(in, buf, 20)), say("one", read(in, buf, 60)), hear("the other"), say("write", write(in, "x", 1)), say("seek", lseek(in, 0, SEEK_SET)); for (int i = 0; i < 3; i++) put("d/same", "1"); hear("made once"), inotify_rm_watch(in, w), hear("end");
    w = inotify_add_watch(in, "d", IN_MODIFY), f = open("d/same", O_WRONLY); for (int i = 0; i < 50; i++) write(f, "x", 1); hear("the same is one"), close(f), inotify_rm_watch(in, w), hear("end");
    // its directory goes, and a file system
    mkdir("e", 0755), w = inotify_add_watch(in, "e", IN_ALL_EVENTS), rmdir("e"), hear("the directory goes"), mkdir("m", 0755), mount("none", "m", "tmpfs", 0, 0), put("m/f", "1"), inotify_add_watch(in, "m", IN_ALL_EVENTS), inotify_add_watch(in, "m/f", IN_ALL_EVENTS), say("umount", umount("m")), hear("unmounted"), close(in);
    // waiting for it, and two who watch the same
    in = inotify_init(), g = inotify_init1(IN_NONBLOCK), inotify_add_watch(in, "d", IN_CREATE), inotify_add_watch(g, "d", IN_CREATE); fflush(stdout); if (!fork()) { usleep(30000), put("d/late", "1"), _exit(0); } n = read(in, buf, sizeof buf), printf("waited: %d %s\n", n, ((struct inotify_event *)buf)->name), wait(0), say("the other, too", read(g, buf, sizeof buf)), close(in), put("d/later", "1"), say("one is left", read(g, buf, sizeof buf)), close(g), unlink("d/late"), unlink("d/later"), unlink("d/q"), unlink("d/same"), say("all gone", rmdir("d"));
    // too many
    mkdir("d", 0755), in = inotify_init1(IN_NONBLOCK), inotify_add_watch(in, "d", IN_CREATE | IN_DELETE); for (int i = 0; i < 9000; i++) put("d/f", ""), unlink("d/f"); int all = 0, over = 0; while ((n = read(in, buf, sizeof buf)) > 0) for (char *q = buf; q < buf + n; ) { struct inotify_event *e = (void *)q; all++, over += e->mask == IN_Q_OVERFLOW && e->wd == -1, q += sizeof *e + e->len; } printf("events %d, said that some are lost: %d\n", all, over), put("d/f", ""), hear("goes on"), unlink("d/f"), close(in), rmdir("d");
}
// many work in a directory that is watched: everything made there is heard exactly once, and somebody comes and goes meanwhile
static void crowd(void) {
    enum { WHO = 8, EACH = 600 }; static unsigned char got[WHO][EACH]; int bad = 0, x; mkdir("c", 0755), in = inotify_init1(0), inotify_add_watch(in, "c", IN_CREATE | IN_MOVED_TO);
    for (int w = 0; w < WHO; w++) if (!fork()) { char n[60], m[60]; for (int i = 0; i < EACH; i++) { sprintf(n, "c/%d %d", w, i), sprintf(m, "c/gone %d", w), put(n, "1"); if (i % 3 == 0) rename(n, m); else unlink(n); if (i % 64 == 0) usleep(100); } _exit(0); }
    int other = fork(); if (!other) for (;;) { int k = inotify_init1(IN_NONBLOCK); for (int i = 0; i < 20; i++) { int w = inotify_add_watch(k, "c", IN_ALL_EVENTS); read(k, buf, sizeof buf); if (i % 2) inotify_rm_watch(k, w); } close(k); }
    int made = 0, moved = 0; while (made < WHO * EACH || moved < WHO * EACH / 3) { int n = read(in, buf, sizeof buf); if (n <= 0) { bad += 1000; break; } for (char *q = buf; q < buf + n; ) { struct inotify_event *e = (void *)q; int w, i; if (e->mask == IN_CREATE && sscanf(e->name, "%d %d", &w, &i) == 2 && w < WHO && i < EACH && !got[w][i]) got[w][i] = 1, made++; else if (e->mask == IN_MOVED_TO) moved++; else bad++; q += sizeof *e + e->len; } }
    kill(other, 9); while (wait(&x) > 0); printf("made %d, moved %d, wrong %d\n", made, moved, bad), close(in);
}
// ---- fanotify: the same from a whole mount or file system, with the files themselves
#define FAN(f, how, mask, at, path) syscall(SYS_fanotify_mark, f, how, (unsigned long)(mask), at, path)
static int fan(unsigned how, unsigned opens) { return syscall(SYS_fanotify_init, how, opens); }
struct told { unsigned len; unsigned char version, none; unsigned short head; unsigned long long mask __attribute__((aligned(8))); int fd, pid; };
static void told(int f, const char *what) {
    static char b[8192] __attribute__((aligned(8))); long r, all = 0; tcdrain(1); printf("%s:", what);
    while ((r = read(f, b, sizeof b)) > 0) for (char *p = b; p < b + r; p += ((struct told *)p)->len) {
        struct told *t = (void *)p; char l[40], n[200] = "none"; sprintf(l, "/proc/self/fd/%d", t->fd); long k = t->fd < 0 ? 0 : readlink(l, n, 199); if (k > 0) n[k] = 0;
        printf(" [%llx %s%s%s]", t->mask, n, t->pid == getpid() ? "" : t->pid > 0 ? " by another" : " by nobody", t->len == 24 && t->head == 24 && t->version == 3 ? "" : " strange"), all++; if (t->fd >= 0) close(t->fd);
    }
    printf(" %ld, then %s\n", all, r < 0 ? strerror(errno) : "nothing");
}
static void touch(const char *p) { int f = open(p, O_RDWR | O_CREAT, 0644); char c; write(f, "ab", 2), lseek(f, 0, 0), read(f, &c, 1), close(f); }
static void look(const char *p) { char c; int f = open(p, O_RDONLY); read(f, &c, 1), close(f); }
static void fans(void) {
    struct stat s, z; int f, g, x; char b[100]; mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0), mkdir("/f", 0755), mount("none", "/f", "tmpfs", 0, 0), chdir("/f"), mkdir("d", 0755), mkdir("d/e", 0755), touch("a"), touch("d/b"), touch("d/e/c");
    say("asked before", fan(0x10000, 0)), say("a strange way to open", fan(0, 3)), say("creating", fan(0, O_CREAT)), f = fan(1 | 2 | 0x10, O_RDONLY | O_NOATIME | O_CLOEXEC), say("init", f >= 0 ? 0 : -1), say("closed on exec", fcntl(f, F_GETFD)), say("seek", lseek(f, 0, 0));
    say("nothing wanted", FAN(f, 1, 0, AT_FDCWD, "a")), say("nothing to do", FAN(f, 0, 0x20, AT_FDCWD, "a")), say("two things", FAN(f, 3, 0x20, AT_FDCWD, "a")), say("mount and system", FAN(f, 0x111, 0x20, AT_FDCWD, "a")), say("names", FAN(f, 1, 0x100, AT_FDCWD, "d")), say("no such file", FAN(f, 1, 0x20, AT_FDCWD, "none")), say("not a folder", FAN(f, 9, 0x20, AT_FDCWD, "a")), say("not one of these", FAN(1, 1, 0x20, AT_FDCWD, "a")), say("nothing open", FAN(77, 1, 0x20, AT_FDCWD, "a")), say("not marked", FAN(f, 2, 0x20, AT_FDCWD, "a")), say("a bad address", FAN(f, 1, 0x20, AT_FDCWD, 8)), say("flush with a mask", FAN(f, 0x80 | 4, 0, AT_FDCWD, "a"));
    // one file
    say("a file", FAN(f, 1, 0x3b, AT_FDCWD, "a")), told(f, "at first"), look("a"), touch("d/b"), told(f, "read"), touch("a"), told(f, "written"), look("a"), look("a"), told(f, "twice is one"), look("a"), fork() ? (void)wait(&x) : (look("a"), _exit(0)), told(f, "by a child"), say("less", FAN(f, 2, 0x20, AT_FDCWD, "a")), look("a"), told(f, "no opening"), say("away", FAN(f, 2, 0x1b, AT_FDCWD, "a")), look("a"), told(f, "nothing");
    // a folder, and what is in it
    say("a folder", FAN(f, 1, 0x20, AT_FDCWD, "d")), look("d/b"), look("d"), told(f, "only itself, and not as a folder"), say("as a folder", FAN(f, 1, 0x40000000, AT_FDCWD, "d")), look("d"), look("d/b"), told(f, "itself"), say("what is in it", FAN(f, 1, 0x08000000, AT_FDCWD, "d")), look("d/b"), look("d/e/c"), look("d/e"), told(f, "one level"), say("flush", FAN(f, 0x80, 0, AT_FDCWD, 0)), look("d/b"), told(f, "nothing");
    // all of it
    say("a file system", FAN(f, 0x101, 0x39, AT_FDCWD, "/f")), look("a"), touch("d/b"), look("d/e/c"), look("d"), look("/proc/version"), told(f, "everywhere"), x = open("a", O_RDONLY), told(f, "open"), say("by a descriptor", FAN(f, 0x21, 0x20, x, 0)), close(x), look("a"), look("d/b"), told(f, "one not opened"), touch("a"), told(f, "changed"), look("a"), told(f, "so it is told again"), say("stays", FAN(f, 0x61, 0x3b, AT_FDCWD, "a")), touch("a"), look("a"), told(f, "never"), say("no such mark", FAN(f, 0x12, 0x20, AT_FDCWD, "/f")), say("flush others", FAN(f, 0x90, 0, AT_FDCWD, 0)), look("d/b"), told(f, "still"), say("flush", FAN(f, 0x180, 0, AT_FDCWD, 0)), look("d/b"), told(f, "nothing"), FAN(f, 0x80, 0, AT_FDCWD, 0);
    // a mount, and another view of the same
    mkdir("/f2", 0755), mount("/f", "/f2", 0, MS_BIND, 0), say("a mount", FAN(f, 0x11, 0x20, AT_FDCWD, "/f2")), look("/f/a"), look("/f2/a"), told(f, "one view"), say("the system", FAN(f, 0x101, 0x20, AT_FDCWD, "/f")), look("/f/a"), look("/f2/a"), told(f, "both"), look("/f2/a"), say("an event holds it", umount("/f2")), told(f, "after that"), say("goes", umount("/f2")), look("a"), told(f, "the rest");
    // a program that is started, and one deleted
    int in = open("/notify", O_RDONLY), out = open("prog", O_CREAT | O_WRONLY, 0755); static char part[65536]; long k; while ((k = read(in, part, sizeof part)) > 0) write(out, part, k); close(in), close(out), told(f, "a copy"), FAN(f, 0x80 | 0x100, 0, AT_FDCWD, 0), FAN(f, 0x101, 0x1020, AT_FDCWD, "/f"); if (!fork()) { execl("prog", "prog", "x", NULL), _exit(9); } wait(&x), printf("ended with %x\n", x), told(f, "started"), touch("gone"), unlink("gone"), k = read(f, b, 24), printf("deleted %ld, %d\n", k, fstat(((struct told *)b)->fd, &s) ? -1 : (int)s.st_nlink), close(((struct told *)b)->fd);
    // too little room, waiting, poll, FIONREAD, threads' numbers, writing through it, and the end
    look("a"), say("too small", read(f, b, 23)), say("a bad place", read(f, (void *)8, 24)), told(f, "lost by that"), look("a"), look("d/b"), x = 0, ioctl(f, FIONREAD, &x), printf("waiting %d\n", x); struct pollfd p = {f, POLLIN | POLLOUT, 0}; say("poll", poll(&p, 1, 0)), printf("says %x\n", p.revents), say("write", write(f, "x", 1)), told(f, "two"), say("poll", poll(&p, 1, 0)), printf("says %x\n", p.revents), close(f);
    f = fan(0, O_RDWR), say("one that waits", FAN(f, 1, 8, AT_FDCWD, "a")); if (!fork()) { usleep(50000), touch("a"), _exit(0); } k = read(f, b, 100), wait(&x), printf("got %ld, %llx\n", k, ((struct told *)b)->mask), x = ((struct told *)b)->fd, fstat(x, &s), stat("a", &z), printf("it is that one %d, flags %x\n", s.st_ino == z.st_ino, fcntl(x, F_GETFL) & 0xfff), say("write through it", write(x, "zz", 2)), close(x); fcntl(f, F_SETFL, O_NONBLOCK), told(f, "own changes aren't told"), g = fan(2, 0), FAN(g, 1, 0x20, AT_FDCWD, "a"), look("a"), told(g, "a second one"), told(f, "the first"), close(g);
    if (!fork()) { setuid(1000), say("a user", fan(0, 0)), tcdrain(1), _exit(0); } wait(&x), FAN(f, 0x101, 0x20, AT_FDCWD, "/f"), chdir("/"), say("unmount", umount("/f")), told(f, "gone"), close(f);
}
int main(int argc, char **argv) { if (argc > 1) return 0; setvbuf(stdout, 0, _IOLBF, 0); mkdir("/n", 0755), mount("none", "/n", "tmpfs", 0, 0), chdir("/n"), calls(), crowd(), fans(), tcdrain(1); return 0; }
