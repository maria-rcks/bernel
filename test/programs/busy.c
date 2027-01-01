// A disk that is made read-only, let go and mounted again while programs still work on it. Prints the same on bernel and
// Linux, and the disk must be clean afterwards, see test/busy.sh.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void say(const char *what, long r) { printf("%-60s %s\n", what, r < 0 ? strerror(errno) : "fine"); }
static long size(const char *p) { struct stat s; return stat(p, &s) ? -1 : (long)s.st_size; }
static int again(int flags) { return mount(0, "/w", 0, MS_REMOUNT | flags, 0); }
static int disk(void) { return mount("/dev/vda", "/w", "ext4", 0, 0); }

// Names, attributes, and files that are cut and written, by one of several.
static void works(int me, double until) {
    char d[40], a[80], b[80]; sprintf(d, "/w/%d", me); srand(me);
    for (int i = 0; now() < until; i++) {
        mkdir(d, 0755), sprintf(a, "%s/a name %d", d, rand() % 300), sprintf(b, "%s/another %d", d, rand() % 300);
        int r = 0, f;
        switch (rand() % 8) {
        case 0: case 1: r = mkdir(a, 0755); break;
        case 2: r = rename(a, b); break;
        case 3: r = rmdir(b); break;
        case 4: r = chmod(d, 0700 + rand() % 64); break;
        case 5: r = symlink("somewhere", b); break;
        case 6: r = unlink(b); break;
        default: f = open(b, O_CREAT | O_WRONLY | (rand() % 2 ? O_TRUNC : 0), 0644), r = f; if (f >= 0) { char x[9000]; memset(x, me, sizeof x), r = write(f, x, rand() % sizeof x); if (rand() % 40 == 0) fsync(f); close(f); }
        }
        if (r < 0 && errno != EROFS && errno != EEXIST && errno != ENOENT && errno != ENOTDIR && errno != EISDIR && errno != ENOTEMPTY) { say("what no disk may say", r); _exit(1); }
        // It mustn't be busy all the time, or nobody ever gets it read-only.
        usleep(1000);
    }
}

// A disk that began as ext3: files from then have no extents. bernel can only read those, but nothing else may suffer.
static int old(void) {
    say("mount", disk()); char b[9000] = {0}; int f = open("/w/from then", O_RDONLY), good = read(f, b, sizeof b) == 8192; close(f);
    for (int i = 0; i < 8192; i++) good &= b[i] == 'x';
    printf("read: %s\n", good ? "right" : "wrong"), say("cut", open("/w/from then", O_WRONLY | O_TRUNC)), printf("it has %ld bytes\n", size("/w/from then"));
    // Its directories are of that kind, too. The disk as a whole must still be one that can be written.
    say("a new name", open("/w/new", O_CREAT | O_WRONLY, 0644)); char m[4000] = {0}; mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0), f = open("/proc/mounts", O_RDONLY), read(f, m, sizeof m - 1), close(f);
    char *line = strstr(m, " /w ext4 "); printf("still writable: %d\n", line && !strncmp(line, " /w ext4 rw", 11)), say("umount", umount("/w"));
    puts("old ends"), tcdrain(1), reboot(RB_AUTOBOOT);
}

// Directories that move at the moment somebody makes a file in them: each once, so that nobody puts a wrong checksum right again.
static int moves(void) {
    enum { MOST = 8000 }; char a[40], b[40]; int st, bad = 0; mkdir("/w/from", 0755), mkdir("/w/to", 0755);
    for (int i = 0; i < MOST; i++) sprintf(a, "/w/from/%d", i), bad += mkdir(a, 0755) != 0;
    int *at = mmap(0, 4096, 3, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    for (int k = 0; k < 2; k++) if (!fork()) {
        for (int i = 0; i < MOST; i++) {
            sprintf(a, "/w/from/%d", i), sprintf(b, "/w/to/%d", i); int d = open(a, O_RDONLY | O_DIRECTORY);
            __atomic_add_fetch(&at[i % 2], 1, __ATOMIC_SEQ_CST); while (__atomic_load_n(&at[i % 2], __ATOMIC_SEQ_CST) < 2 * (i / 2 + 1)) ;
            for (volatile int j = (k ? i % 97 : i / 97 % 97) * 20; j > 0; j--) ;
            if (k) { int f = openat(d, "f", O_CREAT | O_WRONLY, 0644); if (f < 0) bad++; close(f); } else bad += rename(a, b) != 0;
            close(d);
        }
        _exit(bad != 0);
    }
    while (wait(&st) > 0) bad += st != 0;
    return bad;
}

int main(int argc, char **argv) {
    mkdir("/w", 0755), mkdir("/v", 0755), mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0);
    setvbuf(stdout, 0, _IOLBF, 0);
    if (argc > 1) return old();
    int st, bad = 0;
    say("mount", disk());

    // ---- read-only in the middle of it
    double until = now() + 8;
    for (int i = 0; i < 6; i++) if (!fork()) works(i, until), _exit(0);
    long times = 0, wrong = 0;
    while (now() < until) {
        if (!again(MS_RDONLY)) { times++; if (mkdir("/w/no", 0755) != -1 || errno != EROFS) wrong++; usleep(200); if (again(0)) wrong++; }
        usleep(500);
    }
    while (wait(&st) > 0) bad += st != 0;
    printf("made read-only in the middle: %s, wrong %ld, workers that failed %d\n", times > 20 ? "often" : "too seldom", wrong, bad); if (times <= 20) printf("  %ld times\n", times);

    printf("directories that move while they get a file: %d failed\n", moves());

    // ---- what stands in the way
    int f = open("/w/f", O_CREAT | O_RDWR, 0644); write(f, "0123456789", 10);
    say("read-only with a file open for writing", again(MS_RDONLY)), close(f);
    f = open("/w/gone", O_CREAT | O_RDWR, 0644), write(f, "x", 1), close(f), f = open("/w/gone", O_RDONLY), unlink("/w/gone");
    say("with a deleted file open for reading", again(MS_RDONLY)), close(f);
    say("with nothing open", again(MS_RDONLY));
    f = open("/w/f", O_RDONLY | O_TRUNC), say("cutting a file while opening it to read", f), printf("it has %ld bytes\n", size("/w/f"));
    say("writable again", again(0));
    mount("/w", "/v", 0, MS_BIND, 0), mount(0, "/v", 0, MS_REMOUNT | MS_BIND | MS_RDONLY, 0);
    f = open("/v/f", O_RDONLY | O_TRUNC), say("the same where only this mount is read-only", f), printf("it has %ld bytes\n", size("/w/f"));
    say("truncate there", truncate("/v/f", 1)), say("chmod there", chmod("/v/f", 0600)), umount("/v");

    // ---- let go, and mounted again while the first one still writes
    enum { PIECE = 1 << 20, PIECES = 150 }; char *b = mmap(0, PIECE, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); long there = 0;
    for (int round = 0; round < 4; round++) {
        char name[40]; sprintf(name, "/w/big %d", round); f = open(name, O_CREAT | O_RDWR, 0644);
        umount2("/w", MNT_DETACH);
        for (int i = 0; i < PIECES; i++) memset(b, i + round + 1, PIECE), write(f, b, PIECE);
        close(f), usleep(round * 7000);
        if (disk()) { say("mount again", -1); break; }
        f = open(name, O_RDONLY); int good = 0;
        for (int i = 0; i < PIECES; i++) good += read(f, b, PIECE) == PIECE && b[0] == (char)(i + round + 1) && b[PIECE - 1] == b[0];
        there += good == PIECES, close(f), unlink(name);
    }
    printf("let go and mounted again: %ld of 4 whole\n", there);
    // Two at once: it is one file system, wherever it is seen.
    umount("/w");
    for (int i = 0; i < 2; i++) if (!fork()) _exit(mount("/dev/vda", i ? "/v" : "/w", "ext4", 0, 0) != 0);
    while (wait(&st) > 0) bad += st != 0;
    f = open("/w/both", O_CREAT | O_WRONLY, 0644), write(f, "abc", 3), close(f), printf("mounted by two at once: seen in both %d\n", size("/v/both") == 3);
    say("umount", umount("/v")), say("umount", umount("/w"));
    puts("busy ends"), tcdrain(1), reboot(RB_AUTOBOOT);
}
