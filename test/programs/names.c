// Many processes look names up while others rename, make and delete them in the same folders. A name that always exists
// must always be found, and what is opened under a name must be a file that had that name.
//   names SECONDS [ext4]
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static uint64_t state;
static uint64_t draw(void) { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state; }
static int bad; static long did;
#define WRONG(...) do { if (bad++ < 5) { printf("WRONG: " __VA_ARGS__); puts(""); } } while (0)
// Files hold what they are, so whoever opens one can tell.
static void make(const char *p, const char *what) { int f = open(p, O_CREAT | O_TRUNC | O_WRONLY, 0644); if (f < 0 || write(f, what, strlen(what)) < 0) WRONG("make %s: %s", p, strerror(errno)); close(f); }
static int holds(const char *p, const char *what, int must) {
    char b[60] = {0};
    int f = open(p, O_RDONLY);
    if (f < 0) { if (must) WRONG("%s is missing: %s", p, strerror(errno)); return 0; }
    if (read(f, b, 59) < 0) WRONG("read %s: %s", p, strerror(errno));
    close(f);
    if (strncmp(b, what, strlen(what))) WRONG("%s holds '%s', not '%s'", p, b, what);
    return 1;
}
static void work(int me) {
    char a[200], b[200], t[60];
    int k = draw() % 8, i = draw() % 40;
    switch (me % 8) {
    case 0: case 1: // replace a file that others read all the time
        sprintf(a, "shared/new %d", me), sprintf(b, "shared/always %d", k), sprintf(t, "always %d", k);
        make(a, t); if (rename(a, b)) WRONG("replace %s: %s", b, strerror(errno)); break;
    case 2: // files of one's own change names, short and long, in a folder everybody uses
        sprintf(t, "%d of %d", i, me), sprintf(a, "shared/%s", t), sprintf(b, "shared/%s with a much longer name that doesn't fit into the cache's own object", t);
        if (access(a, F_OK) && access(b, F_OK)) make(a, t);
        if (!access(a, F_OK)) { if (rename(a, b)) WRONG("to %s: %s", b, strerror(errno)); if (!holds(b, t, 1)) break; if (!access(a, F_OK)) WRONG("%s is still there", a); }
        else { if (rename(b, a)) WRONG("to %s: %s", a, strerror(errno)); holds(a, t, 1); }
        break;
    case 3: // folders move, with what is in them
        sprintf(a, "moves/a%d", me), sprintf(b, "moves/b%d", me);
        if (rename(a, b) && rename(b, a)) WRONG("move %s: %s", a, strerror(errno)); break;
    case 6: // everything at once in a folder of one's own: only this process changes it, so every step must work
        for (int j = 0; j < 200; j++) {
            sprintf(a, "own%d/first %d", me, j), sprintf(b, "own%d/second %d", me, j), sprintf(t, "%d", j);
            make(a, t); if (rename(a, b)) WRONG("rename %s: %s", a, strerror(errno));
            struct stat x; if (stat(b, &x)) WRONG("stat %s: %s", b, strerror(errno)); else if (x.st_nlink != 1) WRONG("%s has %d links", b, (int)x.st_nlink);
        }
        for (int j = 0; j < 200; j++) { sprintf(b, "own%d/second %d", me, j); if (unlink(b)) WRONG("unlink %s: %s", b, strerror(errno)); if (!access(b, F_OK)) WRONG("%s is there after it was deleted", b); }
        break;
    case 4: // come and go
        sprintf(a, "shared/short-lived %d", i); if (draw() % 2) make(a, "short-lived"); else unlink(a); break;
    default: // look
        sprintf(a, "shared/always %d", k), sprintf(t, "always %d", k), holds(a, t, 1);
        sprintf(a, "shared/quiet %d", i), sprintf(t, "quiet %d", i), holds(a, t, 1);
        sprintf(a, "shared/never %d", i); if (!access(a, F_OK)) WRONG("%s is there", a);
        int m = 3 + draw() % 4 * 8; struct stat s, u;
        sprintf(a, "moves/a%d/inside", m), sprintf(b, "moves/b%d/inside", m), sprintf(t, "inside %d", m), holds(a, t, 0), holds(b, t, 0);
        // Up from a folder that moves is always the same place.
        sprintf(a, "moves/%c%d/../../shared", draw() % 2 ? 'a' : 'b', m);
        if (!stat(a, &s) && !stat("shared", &u) && s.st_ino != u.st_ino) WRONG("%s leads elsewhere", a);
    }
    did++;
}
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    int seconds = argc > 1 ? atoi(argv[1]) : 5, n = 32, disk = argc > 2;
    mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mkdir("/w", 0755);
    if (disk && mount("/dev/vda", "/w", argv[2], 0, 0)) { perror("mount"); return 2; }
    if (chdir("/w") || mkdir("shared", 0755) || mkdir("moves", 0755)) { perror("start"); return 2; }
    char p[100], t[60];
    for (int i = 0; i < 8; i++) sprintf(p, "shared/always %d", i), sprintf(t, "always %d", i), make(p, t);
    for (int i = 0; i < 40; i++) sprintf(p, "shared/quiet %d", i), sprintf(t, "quiet %d", i), make(p, t);
    for (int m = 3; m < n; m += 8) sprintf(p, "moves/a%d", m), mkdir(p, 0755), sprintf(p, "moves/a%d/inside", m), sprintf(t, "inside %d", m), make(p, t);
    for (int i = 6; i < n; i += 8) sprintf(p, "own%d", i), mkdir(p, 0755);
    for (int i = 0; i < n; i++) if (!fork()) {
        state = 88172645463325252u + i * 0x9e3779b97f4a7c15u;
        struct timespec x; clock_gettime(CLOCK_MONOTONIC, &x); long end = x.tv_sec + seconds;
        do { for (int j = 0; j < 50; j++) work(i); clock_gettime(CLOCK_MONOTONIC, &x); } while (x.tv_sec < end);
        if (i % 8 == 6) { sprintf(p, "own%d", i); if (rmdir(p)) WRONG("rmdir %s: %s", p, strerror(errno)); }
        if (bad) printf("process %d: wrong %d of %ld\n", i, bad, did);
        tcdrain(1), _exit(bad ? 1 : 0);
    }
    int s; while (wait(&s) > 0) if (s) bad++;
    chdir("/"); if (disk && umount("/w")) { perror("umount"); bad++; }
    printf("names: processes with something wrong %d\n", bad);
    tcdrain(1);
    return bad != 0;
}
