// Times what programs do with files, on bernel and Linux. As the first program it mounts what it is told and works
// there: fsbench KIND [seconds per row, in tenths] [processes] [set] [parts]. KIND is ext4, xfs or tmpfs. `set` 2 is the
// second set of inputs, which nobody looks at while tuning. `parts` picks some: s for small files and calls, y for only those
// of them that sync, b for a big file, f for a folder of 100000 files.
//
// Every row prints "row NAME VALUE UNIT". ns is time per operation as a whole machine sees it: with 16 processes, the
// time all of them took divided by all they did. Smaller is better, except for MB/s.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#define MUST(x) do { if ((long)(x) < 0) { printf("FAILED %s:%d %s: %s\n", kind, __LINE__, #x, strerror(errno)); tcdrain(1); _exit(9); } } while (0)
typedef uint64_t u64;
static const char *kind;
static double limit = 0.2;
static int many = 16, set = 1;
static const char *some = "sbf";
static __thread u64 seed = 88172645463325252u;
static u64 draw(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static char *big;                      // 1 MiB of bytes that aren't all alike
static int me;                         // which process this is
static u64 file_bytes = 512u << 20;    // the file for reading and writing in bulk
static char one[200];

static void row(const char *name, int n, double v, const char *unit) { printf("row %s x%d %.4g %s\n", name, n, v, unit); }

// Run `f(i)` for i = 0, 1, ... in n processes at once until the time is up, or `most` times each.
static double timed(int n, u64 most, void (*before)(void), void (*f)(u64), void (*after)(void)) {
    int go[2], done[2];
    MUST(pipe(go)); MUST(pipe(done));
    for (int p = 0; p < n; p++) {
        int pid = fork(); MUST(pid);
        if (pid) continue;
        me = p, seed += p * 0x9e3779b97f4a7c15u, draw(), close(go[1]);
        if (before) before();
        char c = 1; MUST(write(done[1], &c, 1));
        (void)!read(go[0], &c, 1);     // ends when the parent closes it
        double t = now(); u64 i = 0;
        do { for (int k = 0; k < 16 && i < most; k++) f(i++); } while (i < most && now() - t < limit);
        double r[2] = {now() - t, i};
        if (after) after();
        MUST(write(done[1], r, sizeof r)); _exit(0);
    }
    close(done[1]);                    // so a process that dies doesn't leave us waiting for its word
    char c; for (int p = 0; p < n; p++) if (read(done[0], &c, 1) != 1) { printf("FAILED before the start\n"); _exit(9); }
    close(go[0]), close(go[1]);
    double longest = 0, all = 0;
    for (int p = 0; p < n; p++) { double r[2]; if (read(done[0], r, sizeof r) != sizeof r) { printf("FAILED: a process gave no result\n"); tcdrain(1); _exit(9); } if (r[0] > longest) longest = r[0]; all += r[1]; }
    int s; while (wait(&s) > 0) if (s) { printf("FAILED a process of a row\n"); _exit(9); }
    close(done[0]);
    return all / longest;              // operations a second
}
static void ns(const char *name, int n, u64 most, void (*b)(void), void (*f)(u64), void (*a)(void)) { row(name, n, 1e9 / timed(n, most, b, f, a), "ns"); }
static void rate(const char *name, int n, u64 most, double bytes, void (*b)(void), void (*f)(u64), void (*a)(void)) { row(name, n, timed(n, most, b, f, a) * bytes / 1e6, "MB/s"); }

static char own[100], deep[200], name[300], other[300];
static int fd;
static void in_own(void) { sprintf(own, "/w/own%d", me); mkdir(own, 0755); MUST(chdir(own)); }
static void own_file(void) { in_own(); fd = open("f", O_RDWR | O_CREAT, 0644); MUST(fd); MUST(pwrite(fd, big, 65536, 0)); }
static void own_deep(void) { in_own(); mkdir("a", 0755), mkdir("a/b", 0755), mkdir("a/b/c", 0755), mkdir("a/b/c/d", 0755); sprintf(deep, "%s/a/b/c/d/f", own); int f = open(deep, O_CREAT | O_WRONLY, 0644); MUST(f); close(f); }
static void f_open(u64 i) { int f = open("f", O_RDONLY); MUST(f); close(f); }
static void f_open_deep(u64 i) { int f = open(deep, O_RDONLY); MUST(f); close(f); }
static void f_open_same(u64 i) { int f = open("/w/same", O_RDONLY); MUST(f); close(f); }
static void f_stat(u64 i) { struct stat s; MUST(stat("f", &s)); }
static void f_stat_deep(u64 i) { struct stat s; MUST(stat(deep, &s)); }
static void f_stat_none(u64 i) { struct stat s; if (!stat("nothing here", &s)) _exit(9); }
static void f_fstat(u64 i) { struct stat s; MUST(fstat(fd, &s)); }
static u64 piece = 4096;
static void f_read(u64 i) { MUST(pread(fd, big, piece, (i * piece) & 65535 & ~(piece - 1))); }
static void f_write(u64 i) { MUST(pwrite(fd, big, piece, (i * piece) & 65535 & ~(piece - 1))); }
static void f_append(u64 i) { MUST(write(fd, big, piece)); }
static void fresh(void) { in_own(); fd = open("log", O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644); MUST(fd); }
static void gone_log(void) { close(fd), unlink("log"); }
static void f_create(u64 i) { sprintf(name, "new file %lu", i); int f = open(name, O_CREAT | O_EXCL | O_WRONLY, 0644); MUST(f); close(f); }
static void f_rename(u64 i) { sprintf(name, "new file %lu", i), sprintf(other, "moved %lu", i); MUST(rename(name, other)); }
static void f_unlink(u64 i) { sprintf(other, "moved %lu", i); MUST(unlink(other)); }
static void f_mkdir(u64 i) { MUST(mkdir("dir", 0755)); MUST(rmdir("dir")); }
static void f_small(u64 i) { sprintf(name, "small %lu", i % 512); int f = open(name, O_CREAT | O_TRUNC | O_WRONLY, 0644); MUST(f); MUST(write(f, big, 4096)); close(f); }
static void f_fsync(u64 i) { MUST(write(fd, big, piece)); MUST(fsync(fd)); }
static void f_fdatasync(u64 i) { MUST(pwrite(fd, big, 4096, (draw() % 16) * 4096)); MUST(fdatasync(fd)); }
static void f_create_fsync(u64 i) { sprintf(name, "safe %lu", i); int f = open(name, O_CREAT | O_WRONLY, 0644); MUST(f); MUST(write(f, big, 4096)); MUST(fsync(f)); close(f); }
static u64 chunk = 1 << 20;
static int parts = 1;
static u64 part(void) { return file_bytes / parts; }
static void open_big(void) { fd = open("/w/big", O_RDWR); MUST(fd); }
static void f_big_read(u64 i) { MUST(pread(fd, big, chunk, me * part() + i * chunk)); }
static void f_big_write(u64 i) { MUST(pwrite(fd, big, chunk, me * part() + i * chunk)); }
static void f_random_read(u64 i) { MUST(pread(fd, big, 4096, draw() % (file_bytes / 4096) * 4096)); }
static void f_random_write(u64 i) { MUST(pwrite(fd, big, 4096, draw() % (file_bytes / 4096) * 4096)); }

static int disk;
static void mounted(void) {
    if (!strcmp(kind, "tmpfs")) MUST(mount("w", "/w", "tmpfs", 0, "size=3g"));
    else MUST(mount("/dev/vda", "/w", kind, 0, 0));
}
static void again(void) { if (!disk) return; sync(); MUST(umount("/w")); mounted(); }

static u64 listed;
static void f_list(u64 i) {
    static char b[65536]; int d = open("/w/huge", O_RDONLY | O_DIRECTORY); MUST(d); long r; listed = 0;
    while ((r = syscall(SYS_getdents64, d, b, sizeof b)) > 0) for (long at = 0; at < r; at += *(unsigned short *)(b + at + 16)) listed++;
    MUST(r); close(d);
}
static void f_stat_huge(u64 i) { struct stat s; sprintf(name, "/w/huge/entry %lu", draw() % 100000); MUST(stat(name, &s)); }
static double once(void (*f)(u64)) { double t = now(); f(0); return now() - t; }

static void sync_rows(int n) {
    ns("append 4K+fsync", n, -1, fresh, f_fsync, gone_log);
    ns("write 4K+fdatasync", n, -1, own_file, f_fdatasync, 0);
    ns("create+write+fsync", n, 3000, in_own, f_create_fsync, 0);
}

static void big_file(void) {
    sync();
    int f = open("/w/big", O_CREAT | O_RDWR, 0644); MUST(f);
    double t = now(); for (u64 at = 0; at < file_bytes; at += chunk) MUST(pwrite(f, big, chunk, at)); if (disk) MUST(fsync(f));
    row("write a new file, 1 MB at a time, safe", 1, file_bytes / 1e6 / (now() - t), "MB/s"); close(f);
    double keep = limit; limit = 30;
    for (int k = 0; k < 2; k++) {
        int n = parts = k ? many : 1; u64 each = part() / chunk;
        if (disk) { again(); rate("read in order, cold", n, each, chunk, open_big, f_big_read, 0); }
        else rate("read in order, first time", n, each, chunk, open_big, f_big_read, 0);
        rate("read in order, cached", n, each, chunk, open_big, f_big_read, 0);
        rate("write in order over old, not safe yet", n, each, chunk, open_big, f_big_write, 0);
        sync();
        limit = keep;
        ns("read 4K anywhere, cached", n, -1, open_big, f_random_read, 0);
        if (disk) { again(); ns("read 4K anywhere, cold", n, 2000, open_big, f_random_read, 0); }
        limit = 30;
        ns("write 4K anywhere", n, 32000 / n, open_big, f_random_write, 0);
        sync();
    }
    limit = keep; unlink("/w/big");
}

static void folder(void) {
    double t;
    mkdir("/w/huge", 0755);
    t = now(); for (int i = 0; i < 100000; i++) { sprintf(name, "/w/huge/entry %d", i); int g = open(name, O_CREAT | O_WRONLY, 0644); MUST(g); close(g); }
    row("create 100000 in one folder", 1, (now() - t) * 1e9 / 1e5, "ns");
    again();
    row("list 100000, cold", 1, once(f_list) * 1e3, "ms"); if (listed != 100002) { printf("FAILED %lu names\n", listed); tcdrain(1); _exit(9); }
    row("list 100000, again", 1, (once(f_list), once(f_list)) * 1e3, "ms");
    ns("stat one of 100000", 1, -1, 0, f_stat_huge, 0);
    ns("stat one of 100000", many, -1, 0, f_stat_huge, 0);
    t = now(); for (int i = 0; i < 100000; i++) { sprintf(name, "/w/huge/entry %d", i); MUST(unlink(name)); }
    row("delete 100000 from one folder", 1, (now() - t) * 1e9 / 1e5, "ns");
}

int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);         // so a profile knows when a row ends
    kind = argc > 1 ? argv[1] : "ext4"; if (argc > 2) limit = atof(argv[2]) / 10; if (argc > 3) many = atoi(argv[3]); if (argc > 4) set = atoi(argv[4]); if (argc > 5) some = argv[5];
    disk = strcmp(kind, "tmpfs") != 0;
    mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mkdir("/w", 0755);
    int m = open("/xfs.ko", O_RDONLY); if (m >= 0 && !strcmp(kind, "xfs")) MUST(syscall(SYS_finit_module, m, "", 0)); if (m >= 0) close(m);
    mounted();
    if (set == 2) piece = 1000, chunk = 96 << 10, file_bytes = 300 << 20;
    big = malloc(1 << 20); for (int i = 0; i < 1 << 20; i++) big[i] = draw();
    int f = open("/w/same", O_CREAT | O_WRONLY, 0644); MUST(f); close(f);
    int counts[2] = {1, many};
    for (int k = 0; k < 2 && strchr(some, 's'); k++) {
        int n = counts[k];
        ns("open+close", n, -1, own_file, f_open, 0);
        ns("open+close, 5 deep", n, -1, own_deep, f_open_deep, 0);
        ns("open+close, one file for all", n, -1, 0, f_open_same, 0);
        ns("stat", n, -1, own_file, f_stat, 0);
        ns("stat, 5 deep", n, -1, own_deep, f_stat_deep, 0);
        ns("stat, not there", n, -1, own_file, f_stat_none, 0);
        ns("fstat", n, -1, own_file, f_fstat, 0);
        ns("read 4K, cached", n, -1, own_file, f_read, 0);
        ns("write 4K over old", n, -1, own_file, f_write, 0);
        u64 old = piece; piece = set == 2 ? 200 : 100;
        ns("read 100 bytes, cached", n, -1, own_file, f_read, 0);
        ns("append 100 bytes", n, 200000, fresh, f_append, gone_log);
        piece = old;
        ns("append 4K", n, 20000 / n, fresh, f_append, gone_log);
        u64 files = set == 2 ? 700 : 2000;
        double keep = limit; limit = 30;   // all of them, however long it takes: each row needs what the one before made
        ns("create", n, files, in_own, f_create, 0);
        ns("rename", n, files, in_own, f_rename, 0);
        ns("delete", n, files, in_own, f_unlink, 0);
        limit = keep;
        ns("mkdir+rmdir", n, -1, in_own, f_mkdir, 0);
        ns("write a small file", n, -1, in_own, f_small, 0);
        if (disk) sync_rows(n);
    }
    for (int k = 0; k < 2 && strchr(some, 'y'); k++) sync_rows(counts[k]);
    if (strchr(some, 'b')) big_file();
    if (strchr(some, 'f')) folder();
    printf("fsbench done\n");
    tcdrain(1);
    return 0;
}
