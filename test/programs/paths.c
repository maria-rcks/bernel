// Paths, links, renames, directories and sizes, printed so that the output can be compared with Linux. With an argument
// it does all of it in a file system of that kind on /dev/vda, else in tmpfs.
#define _GNU_SOURCE
#include <sys/wait.h>
#include <signal.h>
#include <sys/uio.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <sys/epoll.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <termios.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static void show(const char *p) {
    struct stat s;
    if (lstat(p, &s)) { say(p, -1); return; }
    printf("%s: mode %o links %ld size %ld uid %d gid %d\n", p, s.st_mode, (long)s.st_nlink, S_ISDIR(s.st_mode) ? 0 : (long)s.st_size, s.st_uid, s.st_gid);
}
static void put(const char *p, const char *t) {
    int f = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (f < 0) { say(p, -1); return; }
    if (write(f, t, strlen(t)) != (long)strlen(t)) say("short write", -1);
    close(f);
}
static void get(const char *p) {
    char b[100];
    int f = open(p, O_RDONLY);
    if (f < 0) { say(p, -1); return; }
    long n = read(f, b, 99);
    printf("%s holds '%.*s'\n", p, n < 0 ? 0 : (int)n, b);
    close(f);
}
static int order(const void *a, const void *b) { return strcmp(*(char **)a, *(char **)b); }
static void list(const char *p) {
    DIR *d = opendir(p);
    if (!d) { say(p, -1); return; }
    char *n[5000];
    int k = 0;
    struct dirent *e;
    while ((e = readdir(d)) && k < 5000) { char t[300]; sprintf(t, "%s/%d", e->d_name, e->d_type); n[k++] = strdup(t); }
    closedir(d);
    qsort(n, k, sizeof *n, order);
    printf("%s has %d:", p, k);
    for (int i = 0; i < k && i < 12; i++) printf(" %s", n[i]);
    puts("");
    for (int i = 0; i < k; i++) free(n[i]);
}
static char big[300000], back[300000];
// Room ahead, holes, and zeros that keep their room. `disk` is whether this is a file system that can do the last.
static void room(int disk) {
    #define BLOCKS(what) fstat(f, &s), printf("%s: size %ld blocks %ld\n", what, (long)s.st_size, (long)s.st_blocks)
    #define BYTES(what, a, b, c) printf("%s: %d %d %d\n", what, (pread(f, t, 1, a), t[0]), (pread(f, t, 1, b), t[0]), (pread(f, t, 1, c), t[0]))
    struct stat s; char t[9]; int f = open("room", O_CREAT | O_RDWR, 0644), q[2], r; for (int i = 0; i < (int)sizeof big; i++) big[i] = 'x';
    say("room ahead", fallocate(f, 0, 0, 200000)), BLOCKS("ahead"), say("past the end", fallocate(f, 1, 200000, 100000)), BLOCKS("kept"), say("cut to the same", ftruncate(f, 200000)), BLOCKS("cut"), say("write", pwrite(f, big, 200000, 0)), fsync(f), BLOCKS("written");
    say("a hole", fallocate(f, 3, 10000, 50000)), fsync(f), BLOCKS("hole"), BYTES("its edges", 9999, 10000, 12288), BYTES("the others", 57344, 59999, 60000), say("in one page", fallocate(f, 3, 100001, 7)), BYTES("its edges", 100000, 100001, 100008), say("over the end", fallocate(f, 3, 190000, 1 << 20)), fsync(f), BLOCKS("over the end"), say("fill it", fallocate(f, 0, 0, 200000)), fsync(f), BLOCKS("filled"), BYTES("still", 9999, 10000, 60000);
    r = fallocate(f, 16, 70000, 20000); if (disk) say("zeros", r), BYTES("their edges", 69999, 70000, 90000); else say("zeros", r);
    char *m = mmap(0, 200000, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0); m[20000] = 'm', say("a hole under a mapping", fallocate(f, 3, 16384, 8192)), printf("seen %d %d\n", m[20000], m[16383]), munmap(m, 200000);
    say("a hole that cuts", fallocate(f, 2, 0, 1)), say("no such thing", fallocate(f, 64, 0, 1)), say("two at once", fallocate(f, 19, 0, 1)), say("of no length", fallocate(f, 0, 0, 0)), say("from below", fallocate(f, 0, -1, 9)), say("too far", fallocate(f, 0, 0x7ffffffffffffff0, 99)), close(f), f = open("room", O_RDONLY), say("open to read", fallocate(f, 0, 0, 1)), close(f), say("none", fallocate(99, 0, 0, 1));
    f = open(".", O_RDONLY), say("a directory", fallocate(f, 0, 0, 1)), close(f), pipe(q), say("a pipe", fallocate(q[1], 0, 0, 1)), close(q[0]), close(q[1]), f = open("/dev/null", O_RDWR), say("a device", fallocate(f, 0, 0, 1)), close(f), unlink("room");
}
// Where the data of a file is, and where nothing is.
static void holes_of(const char *what, int f) { printf("%s:", what); long at = 0, d = 0; while ((d = lseek(f, at, SEEK_DATA)) >= 0) printf(" %ld-%ld", d, at = lseek(f, d, SEEK_HOLE)); puts(errno == ENXIO ? "" : strerror(errno)); }
static void holes(void) {
    int f = open("holes", O_CREAT | O_RDWR, 0644); for (int i = 0; i < (int)sizeof big; i++) big[i] = 'x';
    say("data in nothing", lseek(f, 0, SEEK_DATA)), say("hole in nothing", lseek(f, 0, SEEK_HOLE)), ftruncate(f, 16 << 20), say("data in a hole", lseek(f, 0, SEEK_DATA)), say("hole in a hole", lseek(f, 0, SEEK_HOLE)), pwrite(f, "x", 1, (16 << 20) - 1), say("data, for a byte at the end", lseek(f, 0, SEEK_DATA)), say("hole", lseek(f, 0, SEEK_HOLE)), say("data from the last page", lseek(f, 16773120, SEEK_DATA)), say("hole from there", lseek(f, 16773121, SEEK_HOLE)), say("at the end", lseek(f, 16 << 20, SEEK_DATA)), say("hole at the end", lseek(f, 16 << 20, SEEK_HOLE)), say("from below", lseek(f, -1, SEEK_DATA));
    pwrite(f, big, 20000, 1 << 20), pwrite(f, big, 100, 3 << 20), holes_of("pieces", f), fsync(f), holes_of("on the disk", f), fallocate(f, 3, (1 << 20) + 4096, 8192), holes_of("with a hole", f), fallocate(f, 0, 5 << 20, 1 << 20), holes_of("with room", f), pwrite(f, big, 10, (5 << 20) + 50000), holes_of("written in it", f), fsync(f), holes_of("on the disk", f), ftruncate(f, (5 << 20) + 50005), holes_of("cut", f), ftruncate(f, 20 << 20), holes_of("grown", f), say("data stands", lseek(f, (1 << 20) + 100, SEEK_DATA)), say("the place is there", lseek(f, 0, SEEK_CUR)), close(f), unlink("holes");
}
// The same questions to every character device.
static void device(const char *name) {
    printf("== %s\n", name); struct stat s; static char b[8192]; long r; int f = open(name, O_RDWR | O_NONBLOCK | O_NOCTTY); if (f < 0) { say("open", f); return; }
    fstat(f, &s), printf("mode %o device %x size %ld blocks %ld of %ld, links %ld\n", s.st_mode, (int)s.st_rdev, (long)s.st_size, (long)s.st_blocks, (long)s.st_blksize, (long)s.st_nlink);
    long to[] = {0, 7, -7, 1l << 40}; for (int w = 0; w < 6; w++) for (int i = 0; i < 4; i++) { r = lseek(f, to[i], w); printf("%s%ld", i ? " " : "lseek ", r < 0 ? -errno : r); } puts("");
    int quiet = strstr(name, "tty") || strstr(name, "console") || strstr(name, "ptmx");
    if (!quiet) { memset(b, 7, sizeof b), say("read", read(f, b, 5000)), say("position", lseek(f, 0, SEEK_CUR)), say("write", write(f, b, 5000)), say("write nothing", write(f, b, 0)), say("position", lseek(f, 0, SEEK_CUR)); }
    long at[] = {0, 5, 1l << 40, -1}; for (int i = 0; i < 4; i++) say("pread", pread(f, b, quiet ? 0 : 9, at[i])), say("pwrite", pwrite(f, b, quiet ? 0 : 9, at[i]));
    struct iovec v[2] = {{b, 3}, {b + 9, 4}}; if (!quiet) say("readv", readv(f, v, 2)), say("writev", writev(f, v, 2)); say("preadv", preadv(f, v, quiet ? 0 : 2, 3)), say("pwritev", pwritev(f, v, quiet ? 0 : 2, 3));
    for (int e = 0; e < 3 && !quiet; e++) { struct pollfd p = {f, (short[]){POLLIN, POLLIN | POLLOUT, 0x7fff}[e], 0}; say("poll", poll(&p, 1, 0)), printf("says %x\n", p.revents); }
    if (!quiet) { struct pollfd p = {f, POLLRDNORM | POLLWRNORM, 0}; say("by the other names", poll(&p, 1, 1000)), printf("says %x\n", p.revents); }
    int n = -1; if (!quiet) say("FIONREAD", ioctl(f, FIONREAD, &n)), say("TCGETS", ioctl(f, 0x5401, b)), say("BLKGETSIZE64", ioctl(f, 0x80081272, b)), say("nothing known", ioctl(f, 0x1234, b)); say("FIONBIO", ioctl(f, FIONBIO, &(int){1})), n = -1; if (strstr(name, "random")) say("RNDGETENTCNT", ioctl(f, 0x80045200, &n)), printf("%d\n", n);
    say("fsync", fsync(f)), say("fdatasync", fdatasync(f)), say("ftruncate", ftruncate(f, 5)), say("fadvise", posix_fadvise(f, 0, 0, 0)), say("syncfs", syncfs(f)), say("flock", flock(f, LOCK_EX | LOCK_NB)), say("is a terminal", isatty(f));
    int how[] = {MAP_PRIVATE, MAP_SHARED}; for (int i = 0; i < 2; i++) { char *m = mmap(0, 10000, PROT_READ | PROT_WRITE, how[i], f, i ? 0 : 4096); if (m == MAP_FAILED) { say("mmap", -1); continue; } printf("mmap: starts with %d %d\n", m[0], m[9999]); int x, k = fork(); if (!k) m[5000] = 9, _exit(0); waitpid(k, &x, 0), printf("a child's write is %s\n", m[5000] ? "seen" : "not seen"), say("msync", msync(m, 10000, MS_SYNC)), say("munmap", munmap(m, 10000)); } close(f);
    if (!quiet) { f = open(name, O_WRONLY | O_APPEND | O_CREAT | O_TRUNC, 0600), say("append", f < 0 ? -1 : 0), say("write", write(f, "x", 1)), say("position", lseek(f, 0, SEEK_END)), say("read", read(f, b, 1)), say("mmap", mmap(0, 4096, PROT_READ, MAP_PRIVATE, f, 0) == MAP_FAILED ? -1 : 0), close(f); f = open(name, O_RDONLY), say("write to read", write(f, "x", 1)), say("mmap to write", mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0) == MAP_FAILED ? -1 : 0), close(f); }
    say("as a folder", open(name, O_RDONLY | O_DIRECTORY)), say("anew", open(name, O_RDWR | O_CREAT | O_EXCL, 0600));
}
int main(int argc, char **argv) {
    if (argc > 1) { write(5, "", 1); for (;;) pause(); }
    setvbuf(stdout, 0, _IONBF, 0);
    mkdir("/dev", 0755);
    say("mount /dev", mount("dev", "/dev", "devtmpfs", 0, 0) < 0 && errno != EBUSY ? -1 : 0);
    say("mkdir", mkdir("/w", 0755));
    if (argc > 1) say("mount the disk", mount("/dev/vda", "/w", argv[1], 0, 0));
    else say("mount tmpfs", mount("w", "/w", "tmpfs", 0, 0));
    say("mount a bad kind", mount("w", "/w", "nothing", 0, 0));
    say("chdir", chdir("/w"));
    char cwd[200];
    puts(getcwd(cwd, sizeof cwd) ? cwd : "none");
    umask(022);
    // making things
    say("mkdir a", mkdir("a", 0777)), say("again", mkdir("a", 0777)), say("with a slash", mkdir("b/", 0700));
    say("in nothing", mkdir("x/y", 0777)), say("the root", mkdir("/", 0777)), say("a dot", mkdir("a/.", 0777));
    put("a/f", "hello"), get("a/f"), show("a/f"), show("a"), show("b");
    say("exclusive", open("a/f", O_CREAT | O_EXCL | O_RDWR, 0600));
    say("below a file", open("a/f/g", O_RDONLY)), say("a file with a slash", open("a/f/", O_RDONLY));
    say("make with a slash", open("a/new/", O_CREAT | O_RDWR, 0600));
    say("write a directory", open("a", O_RDWR)), say("not a directory", open("a/f", O_DIRECTORY));
    say("an empty path", open("", O_RDONLY)), say("dots", access("a/../a/./f", R_OK));
    say("up from the top", access("/../../w/a/f", F_OK));
    char longer[300];
    memset(longer, 'n', 299), longer[299] = 0;
    say("too long a name", open(longer, O_CREAT | O_RDWR, 0600)), longer[255] = 0;
    say("the longest", close(open(longer, O_CREAT | O_RDWR, 0600))), say("find it", access(longer, F_OK)), say("drop it", unlink(longer));
    // links
    say("link", link("a/f", "b/f2")), show("b/f2"), say("link a directory", link("a", "c"));
    say("symlink", symlink("a/f", "s")), show("s"), get("s");
    say("symlink to a directory", symlink("/w/a", "d")), get("d/f"), show("d/f"), show("d");
    char t[100] = {0};
    say("readlink", readlink("s", t, 99)), puts(t), say("readlink of a file", readlink("a/f", t, 99)), say("cut short", readlink("d", t, 3));
    say("a loop", symlink("loop", "loop")), say("open it", open("loop", O_RDONLY)), say("don't follow", open("s", O_RDONLY | O_NOFOLLOW));
    say("dangling", symlink("nowhere", "dang")), say("open it", open("dang", O_RDONLY)), say("make through it", close(open("dang", O_CREAT | O_WRONLY, 0644))), show("nowhere");
    say("exclusive at a link", open("dang", O_CREAT | O_EXCL | O_WRONLY, 0644));
    char far[700] = "";
    for (int i = 0; i < 45; i++) strcat(far, "d/../");
    say("too many links", access(far, F_OK));
    // renames
    say("rename", rename("a/f", "a/g")), say("gone", access("a/f", F_OK)), get("a/g");
    put("a/h", "other"), say("over a file", rename("a/g", "a/h")), get("a/h"), show("b/f2");
    say("to its other name", rename("a/h", "b/f2")), show("a/h"), show("b/f2");
    say("directory over a file", rename("b", "a/h")), say("file over a directory", rename("a/h", "b"));
    say("into itself", rename("a", "a/b/c")), mkdir("a/sub", 0755), say("really into itself", rename("a", "a/sub/x"));
    mkdir("e", 0755), say("over an empty directory", rename("a/sub", "e")), show("a"), say("over a full one", rename("e", "b"));
    say("move a directory", rename("b", "e/b")), show("e"), show("."), get("e/b/f2"), say("no replace", syscall(SYS_renameat2, AT_FDCWD, "s", AT_FDCWD, "d", 1));
    room(argc > 1), holes();
    int ends[2]; pipe(ends), say("advice about a pipe", posix_fadvise(ends[0], 0, 0, 4)), say("about nothing", posix_fadvise(99, 0, 0, 4)), close(ends[0]), close(ends[1]), ends[0] = open("e/b/f2", O_RDONLY), say("about a file", posix_fadvise(ends[0], 0, 0, 4)), say("none there is", posix_fadvise(ends[0], 0, 0, 6)), say("less than nothing", posix_fadvise(ends[0], 0, -1, 4)), close(ends[0]);
    // two names that change places
    #define SWAP(a, b, how) syscall(SYS_renameat2, AT_FDCWD, a, AT_FDCWD, b, how)
    #define LONG "a name of more than forty bytes, which lies in an object of its own"
    mkdir("x", 0755), mkdir("y", 0700), put("x/f", "one"), put("y/g", "two"), put("x/" LONG, "long"), mkdir("x/d", 0755), put("x/d/in", "in d"), mkdir("y/e", 0711), mkdir("y/e/deep", 0755);
    say("exchange", SWAP("x/f", "y/g", 2)), get("x/f"), get("y/g"), say("in one directory", SWAP("x/f", "x/d", 2)), get("x/f/in"), get("x/d"), say("and back", SWAP("x/d", "x/f", 2)), list("x");
    say("directories", SWAP("x/d", "y/e", 2)), show("x/d"), show("y/e"), show("x/d/deep/../../../y/e/in"), say("a file and a directory", SWAP("x/f", "y/e", 2)), get("x/f/in"), get("y/e"), show("x"), show("y"), list("x/f/..");
    say("short and long", SWAP("y/g", "x/" LONG, 2)), get("y/g"), get("x/" LONG), say("no such file", SWAP("x/f", "x/no", 2)), say("nor here", SWAP("x/no", "x/f", 2)), say("and keep", SWAP("x/f", "x/d", 3)), say("into itself", SWAP("x", "x/d", 2)), say("out of itself", SWAP("x/d", "x", 2)), say("a file with a slash", SWAP("x", "y/g/", 2)), say("with itself", SWAP("x", "x", 2));
    unlink("x/f/in"), unlink("y/e"), unlink("y/g"), unlink("x/" LONG), rmdir("x/d/deep"), say("empty", rmdir("x/d")), say("empty", rmdir("x/f")), say("empty", rmdir("x")), say("empty", rmdir("y"));
    say("the parent", rename("e", "e/b/..")), say("over its parent", rename("e/b/f2", "e"));
    // taking away
    say("rmdir a full one", rmdir("e")), say("unlink a directory", unlink("e")), say("rmdir a file", rmdir("a/h")), say("rmdir .", rmdir("e/.")), say("rmdir ..", rmdir("e/.."));
    int f = open("a/h", O_RDWR);
    say("unlink while open", unlink("a/h")), say("once more", unlink("a/h")), show("e/b/f2"), say("unlink the last", unlink("e/b/f2"));
    struct stat s;
    fstat(f, &s), printf("open and gone: links %ld size %ld\n", (long)s.st_nlink, (long)s.st_size);
    say("still readable", read(f, t, 99)), close(f);
    say("cd to one that goes", chdir("e/b")), say("rmdir", rmdir("../b")), say("make there", open("z", O_CREAT | O_RDWR, 0600)), say("cwd", (long)getcwd(cwd, 200) > 0 ? 0 : -1);
    chdir("/w"), list("."), list("e"), say("mounted", rmdir("/w"));
    // bytes
    for (int i = 0; i < (int)sizeof big; i++) big[i] = i * 7 + i / 4096;
    f = open("big", O_CREAT | O_RDWR | O_TRUNC, 0640);
    say("write", write(f, big, sizeof big)), say("at an odd place", pwrite(f, big, 5000, 4000)), memcpy(big + 4000, big, 5000);
    say("seek", lseek(f, 0, SEEK_CUR)), say("read back", pread(f, back, sizeof back, 0)), say("same", memcmp(big, back, sizeof big));
    say("past the end", pread(f, back, 10, 400000)), say("seek to the end", lseek(f, -10, SEEK_END)), say("the rest", read(f, back, 100)), say("then", read(f, back, 100));
    say("seek before the start", lseek(f, -1, SEEK_SET)), say("seek badly", lseek(f, 0, 9));
    say("read nothing", pread(f, back, 0, 0)), say("write nothing", pwrite(f, big, 0, 0));
    say("a hole", pwrite(f, "end", 3, 1000000)), say("read it", pread(f, back, 100, 500000)), say("zeros", back[0] | back[99]), show("big");
    say("cut", ftruncate(f, 5001)), say("grow", ftruncate(f, 9000)), say("read", pread(f, back, 10000, 0)), say("kept", memcmp(big, back, 5001));
    int z = 0;
    for (int i = 5001; i < 9000; i++) z |= back[i];
    say("the rest is zero", z), say("cut to nothing", truncate("big", 0)), show("big"), say("cut a directory", truncate("a", 0));
    say("write to nowhere", pwrite(f, (void *)8, 10, 0)), say("half a buffer", pwrite(f, big, 100, 1l << 62)), close(f);
    f = open("big", O_WRONLY | O_APPEND);
    say("append", write(f, "one", 3)), lseek(f, 0, SEEK_SET), say("append", write(f, "two", 3)), say("read a write-only one", read(f, t, 1)), close(f), get("big");
    f = open("big", O_RDONLY), say("write a read-only one", write(f, "x", 1)), say("truncate it", ftruncate(f, 1)), say("fsync", fsync(f)), close(f);
    // what files are
    say("chmod", chmod("big", 04755)), show("big"), say("chown", chown("big", 5, 6)), show("big"), say("fchmodat", fchmodat(AT_FDCWD, "big", 0600, 0)), show("big");
    struct timespec ts[2] = {{1000000000, 123456789}, {1100000000, 987654321}};
    say("utimens", utimensat(AT_FDCWD, "big", ts, 0)), stat("big", &s);
    printf("times %ld.%09ld %ld.%09ld\n", s.st_atim.tv_sec, s.st_atim.tv_nsec, s.st_mtim.tv_sec, s.st_mtim.tv_nsec);
    ts[0].tv_nsec = UTIME_OMIT, ts[1].tv_sec = 1200000000, utimensat(AT_FDCWD, "big", ts, 0), stat("big", &s), printf("times %ld %ld\n", s.st_atim.tv_sec, s.st_mtim.tv_sec);
    // relative to a directory
    int d = open("a", O_RDONLY | O_DIRECTORY);
    f = openat(d, "rel", O_CREAT | O_RDWR, 0644), say("openat", f >= 0), close(f), list("a"), say("unlinkat", unlinkat(d, "rel", 0)), say("mkdirat", mkdirat(d, "m", 0755)), say("rmdir", unlinkat(d, "m", AT_REMOVEDIR));
    f = open("big", O_RDONLY), say("from a file", openat(f, "x", O_RDONLY)), close(f), say("from nothing", openat(77, "x", O_RDONLY)), f = openat(77, "/w/big", O_RDONLY), say("absolute anyway", f >= 0), close(f);
    say("read a directory", read(d, t, 1)), say("fstat empty path", fstatat(d, "", &s, AT_EMPTY_PATH)), printf("%o\n", s.st_mode), say("fchdir", fchdir(d)), puts(getcwd(cwd, 200)), chdir("/w"), close(d);
    // many names
    mkdir("many", 0755);
    int bad = 0;
    for (int i = 0; i < 3000; i++) { char n[60]; sprintf(n, "many/a file with number %d", i); int g = open(n, O_CREAT | O_EXCL | O_WRONLY, 0644); if (g < 0) bad++; close(g); }
    say("many made badly", bad), list("many");
    for (int i = 0; i < 3000; i += 2) { char n[60]; sprintf(n, "many/a file with number %d", i); if (unlink(n)) bad++; }
    for (int i = 0; i < 3000; i++) { char n[60]; sprintf(n, "many/a file with number %d", i); if (access(n, F_OK) != (i % 2 ? 0 : -1)) bad++; }
    say("half gone, wrong", bad), list("many"), say("rmdir", rmdir("many"));
    for (int i = 1; i < 3000; i += 2) { char n[60]; sprintf(n, "many/a file with number %d", i); if (unlink(n)) bad++; }
    say("all gone, wrong", bad), say("rmdir", rmdir("many"));
    // several pieces at once
    char p1[4], p2[6000], p3[3]; struct iovec v[4] = {{"ab", 2}, {"", 0}, {big, 6000}, {"yz", 2}}, w[3] = {{p1, 4}, {p2, 6000}, {p3, 3}}; int pp[2];
    f = open("vec", O_CREAT | O_RDWR | O_TRUNC, 0644), say("writev", writev(f, v, 4)), say("small", writev(f, v, 2)), say("place", lseek(f, 0, SEEK_CUR)), say("pwritev", pwritev(f, v, 2, 100)), say("place", lseek(f, 0, SEEK_CUR)), lseek(f, 0, SEEK_SET);
    say("readv", readv(f, w, 3)), say("same", !memcmp(p1, "ab", 2) && !memcmp(p1 + 2, big, 2) && !memcmp(p2, big + 2, 96) && !memcmp(p2 + 96, "ab", 2) && !memcmp(p3, "zab", 3)), say("rest", readv(f, w, 3)), say("preadv", preadv(f, w, 1, 6000)), printf("%.4s\n", p1), say("past", preadv(f, w, 3, 99999)), say("before", preadv(f, w, 1, -5)), say("preadv2 here", syscall(327, f, w, 1, -1L, -1L, 0)), say("pwritev2 synced", syscall(328, f, v, 1, 0L, 0L, 2)), say("bad flag", syscall(328, f, v, 1, 0L, 0L, 0x4000));
    say("none", writev(f, v, 0)), say("only empty", writev(f, v + 1, 1)), say("too many", writev(f, v, 1025)), v[1].iov_len = -1, say("negative", writev(f, v, 2)), v[1] = (struct iovec){(void *)-4096, 5}, say("bad piece", writev(f, v, 2)), v[1] = (struct iovec){"", 0}, close(f);
    f = open("vec", O_WRONLY | O_APPEND), say("append", writev(f, v, 2)), stat("vec", &s), say("size", s.st_size), say("can't read", readv(f, w, 1)), close(f), f = open("vec", O_RDONLY), say("can't write", writev(f, v, 1)), close(f), unlink("vec");
    pipe(pp), say("pipe", writev(pp[1], v, 4)), say("pipe place", pwritev(pp[1], v, 1, 0)), say("what is there", readv(pp[0], w, 3)), write(pp[1], big, 3), say("less", readv(pp[0], w, 3)), signal(SIGPIPE, SIG_IGN), close(pp[0]), say("nobody", writev(pp[1], v, 1)), close(pp[1]), say("closed", readv(pp[1], w, 1));
    // a program that runs can't be written to, and one that is open for writing can't be run
    int src = open("/paths", O_RDONLY), dst = open("prog", O_CREAT | O_RDWR, 0755), part, k, x; while ((part = read(src, big, 65536)) > 0) write(dst, big, part); close(src); if (!(k = fork())) { execl("/w/prog", "prog", "wait", NULL), _exit(errno == ETXTBSY ? 7 : 9); } waitpid(k, &x, 0), say("open for writing", WEXITSTATUS(x)), close(dst);
    pipe(pp); if (!(k = fork())) { dup2(pp[1], 5), execl("/w/prog", "prog", "wait", NULL), _exit(9); } read(pp[0], t, 1), say("write to it", open("prog", O_WRONLY)), say("cut it open", open("prog", O_RDONLY | O_TRUNC)), say("cut it", truncate("prog", 5)), f = open("prog", O_RDONLY), say("read it", f >= 0), close(f), say("new rights", chmod("prog", 0700)), say("another name", rename("prog", "prog2")), say("still runs", open("prog2", O_RDWR)); if (!fork()) _exit(0); wait(0), say("and still", open("prog2", O_RDWR)), kill(k, 9), waitpid(k, &x, 0), f = open("prog2", O_RDWR), say("ended", f >= 0), close(f), say("cut it", truncate("prog2", 5)), unlink("prog2"), close(pp[0]), close(pp[1]);
    // devices
    f = open("/dev/null", O_RDWR), say("null", write(f, big, 1000)), say("empty", read(f, t, 9)), close(f);
    f = open("/dev/zero", O_RDWR), t[0] = 1, say("zero", read(f, t, 99)), say("is", t[0]), close(f);
    f = open("/dev/full", O_RDWR), say("full", write(f, big, 1000)), close(f);
    mkdir("/dev/pts", 0755), mount("pts", "/dev/pts", "devpts", 0, 0);
    const char *devs[] = {"/dev/null", "/dev/zero", "/dev/full", "/dev/random", "/dev/urandom", "/dev/ptmx", "/dev/ttyS0", "/dev/console", "/dev/tty"}; for (int i = 0; i < 9; i++) device(devs[i]);
    int pi[2]; pipe(pi), say("a pipe", lseek(pi[0], 0, 0)), say("strange", lseek(pi[0], 0, 9)), say("fsync", fsync(pi[0]));
    // Waiting for data by its other name.
    struct pollfd pn = {pi[0], POLLRDNORM, 0}; int ep = epoll_create1(0); struct epoll_event ev = {EPOLLRDNORM}, got; epoll_ctl(ep, EPOLL_CTL_ADD, pi[0], &ev);
    for (int i = 0; i < 2; i++) { if (!fork()) { usleep(30000), write(pi[1], "x", 1), _exit(0); } if (i) say("epoll", epoll_wait(ep, &got, 1, 3000)), printf("says %x\n", got.events); else say("poll", poll(&pn, 1, 3000)), printf("says %x\n", pn.revents); read(pi[0], t, 1), wait(0); } close(ep), close(pi[0]), close(pi[1]);
    say("mknod", mknod("nod", S_IFCHR | 0666, 0x103)), f = open("nod", O_WRONLY), say("write it", write(f, "x", 1)), close(f), unlink("nod"), say("fifo", mkfifo("ff", 0644)), show("ff"), unlink("ff");
    // unmounting
    unlink("s"), unlink("d"), unlink("loop"), unlink("dang"), unlink("nowhere"), list(".");
    say("busy", umount("/w")), chdir("/"), f = open("/w/big", O_RDONLY), say("still busy", umount("/w")), close(f), say("free", umount("/w")), say("gone", access("/w/big", F_OK)), say("twice", umount("/w")), say("rmdir", rmdir("/w"));
    tcdrain(1);
    return 0;
}
