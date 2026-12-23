// One disk that goes back and forth between bernel and Linux: each prints what it finds, changes a good part of it, and
// prints what it leaves. What one leaves the other must find. test/exchange.sh runs it.
//   exchange make|change SEED
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
static uint64_t state;
static uint64_t draw(void) { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state; }
static int bad;
#define WRONG(...) do { if (bad++ < 8) { printf("WRONG: " __VA_ARGS__); printf(": %s\n", strerror(errno)); } } while (0)
static uint64_t mix(uint64_t h, const void *p, size_t n) { for (const unsigned char *c = p; n--; c++) h = (h ^ *c) * 0x100000001b3; return h ^ h >> 29; }
static char data[1 << 16];

// ---- what is there: every name, looked up by name, with kind, rights, links, size and content. The order of a listing
// may differ, so the parts are added up
static long names;
static uint64_t look(const char *at) {
    DIR *d = opendir(at);
    if (!d) { WRONG("open %s", at); return 0; }
    uint64_t all = 0; long here = 0;
    struct dirent *e;
    while (errno = 0, e = readdir(d)) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || !strcmp(e->d_name, "lost+found")) continue;
        char p[5000]; snprintf(p, sizeof p, "%s/%s", at, e->d_name);
        struct stat s; here++;
        if (lstat(p, &s)) { WRONG("listed, but not there: %s", p); continue; }
        if (s.st_ino != e->d_ino) WRONG("%s has two numbers", p);
        uint64_t h = mix(14695981039346656037u, e->d_name, strlen(e->d_name));
        uint64_t what[5] = {s.st_mode, S_ISDIR(s.st_mode) ? 0 : s.st_nlink, S_ISDIR(s.st_mode) ? 0 : s.st_size, s.st_mtim.tv_sec, s.st_uid};
        h = mix(h, what, sizeof what);
        if (S_ISDIR(s.st_mode)) { uint64_t in = look(p); h = mix(h, &in, 8); }
        if (S_ISLNK(s.st_mode)) { ssize_t n = readlink(p, data, sizeof data); if (n != s.st_size) WRONG("link %s", p); else h = mix(h, data, n); }
        if (S_ISREG(s.st_mode)) {
            int f = open(p, O_RDONLY); ssize_t n; if (f < 0) WRONG("open %s", p);
            while ((n = read(f, data, sizeof data)) > 0) h = mix(h, data, n);
            if (n < 0) WRONG("read %s", p);
            close(f);
        }
        all += h;
    }
    if (errno) WRONG("list %s", at);
    closedir(d); names += here;
    if (at[2] == '/' && !strchr(at + 3, '/')) printf("  %s: %ld names, %016lx\n", at + 3, here, (unsigned long)all);
    return all;
}

// ---- changes
static const int sizes[] = {5, 60, 310, 1000, 5000, 24000};
static void name_of(char *to, int d, long i) { int n = sprintf(to, "/d/names %d/%ld", d, i); int more = (i * 7919 + d) % 5 ? i * 31 % 23 : 60 + i % 150; while (more--) to[n++] = 'a' + (i + more) % 26; to[n] = 0; }
static void put(const char *p, uint64_t seed) { int f = open(p, O_CREAT | O_WRONLY | O_TRUNC, 0600 | seed % 0200); char t[100]; int n = sprintf(t, "%lx in %s", (unsigned long)seed, "a small file"); if (f < 0 || write(f, t, seed % 9 ? n : 0) < 0) WRONG("make %s", p); close(f); }
static void change(int seed, int first) {
    char p[400], q[400];
    for (int d = 0; d < 6; d++) {
        long n = sizes[d];
        sprintf(p, "/d/names %d", d); if (first && mkdir(p, 0755)) WRONG("mkdir %s", p);
        // the first time all of them, later a part, and names that weren't there before
        for (long i = first ? 0 : draw() % 4; i < n; i += first ? 1 : 1 + draw() % 6) {
            name_of(p, d, i); struct stat s; int there = !lstat(p, &s);
            switch (first ? 0 : draw() % 4) {
            case 0: put(p, draw()); break;
            case 1: if (there && unlink(p)) WRONG("unlink %s", p); break;
            case 2: name_of(q, d, i + n * seed); if (there && rename(p, q)) WRONG("rename %s", p); break;
            case 3: name_of(q, draw() % 6, i + 100000L * seed); if (there && link(p, q) && errno != EEXIST) WRONG("link %s", p); break;
            }
        }
    }
    // a file in many pieces, one with holes, one that shrinks and grows
    for (int k = 0; k < 3; k++) {
        sprintf(p, "/d/big %d", k); int f = open(p, O_CREAT | O_RDWR, 0644); if (f < 0) WRONG("open %s", p);
        sprintf(q, "/d/other %d", k); int g = open(q, O_CREAT | O_RDWR, 0644);
        for (int i = 0; i < 700; i++) {
            long at = k == 0 ? i * 8192L : (draw() % 3000) * (k == 1 ? 40960 : 4099); int len = 1 + draw() % 9000;
            for (int j = 0; j < len; j++) data[j] = j * 13 + i + seed;
            if (pwrite(f, data, len, at) != len) WRONG("write %s", p);
            if (i % 3 == 0) { if (pwrite(g, data, 4096, i * 4096L) != 4096) WRONG("write %s", q); if (k == 0) fsync(f); }
            if (k == 2 && i % 90 == 0 && ftruncate(f, draw() % 9000000)) WRONG("cut %s", p);
        }
        close(f), close(g);
    }
    // folders that come and go, and links
    for (int i = 0; i < 40; i++) {
        sprintf(p, "/d/folder %d", i); struct stat s;
        if (lstat(p, &s)) { if (mkdir(p, 0711)) WRONG("mkdir %s", p); for (int j = 0; j < 3; j++) { sprintf(q, "%s/%d", p, j); put(q, draw()); } sprintf(q, "%s/to", p); char t[300]; memset(t, 'x', 300); t[i % 2 ? 20 : 200] = 0; if (symlink(t, q)) WRONG("symlink %s", q); }
        else if (draw() % 2) { for (int j = 0; j < 3; j++) { sprintf(q, "%s/%d", p, j); if (unlink(q)) WRONG("unlink %s", q); } sprintf(q, "%s/to", p); if (unlink(q)) WRONG("unlink %s", q); if (rmdir(p)) WRONG("rmdir %s", p); }
    }
}

int main(int n, char **v) {
    int first = n > 1 && !strcmp(v[1], "make"), seed = n > 2 ? atoi(v[2]) : 1;
    state = seed * 0x9e3779b97f4a7c15u | 1;
    mkdir("/dev", 0755), mount("devtmpfs", "/dev", "devtmpfs", 0, 0), mkdir("/d", 0755);
    if (mount("/dev/vda", "/d", "ext4", 0, 0)) { printf("WRONG: mount: %s\n", strerror(errno)); tcdrain(1); return 1; }
    puts("found"); uint64_t h = look("/d"); printf("found %ld names, %016lx\n", names, (unsigned long)h);
    change(seed, first);
    // from the disk, not from memory
    if (umount("/d") || mount("/dev/vda", "/d", "ext4", 0, 0)) WRONG("mount again");
    names = 0, puts("left"), h = look("/d"); printf("left %ld names, %016lx\n", names, (unsigned long)h);
    if (umount("/d")) WRONG("umount");
    printf("exchange done, wrong: %d\n", bad), tcdrain(1);
    return !!bad;
}
