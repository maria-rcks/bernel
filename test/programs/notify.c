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
int main(void) { setvbuf(stdout, 0, _IOLBF, 0); mkdir("/n", 0755), mount("none", "/n", "tmpfs", 0, 0), chdir("/n"), calls(), crowd(), tcdrain(1); return 0; }
