// Damages an ext4 disk in many ways, and does with each what a program might. Nothing it finds there may stop the
// kernel or make it lose memory. Runs as the first program, with the disk to damage as /dev/vda:
//   fuzzdisk SECONDS SEED [first] [count]
// It prints the number of each round, so a panic can be repeated with the same seed, that number as `first` and 1 as
// `count`. Every round depends only on the seed and its number.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
typedef uint64_t u64;
typedef uint32_t u32;
static u64 state;
static u64 mix(u64 n) { n = (n ^ n >> 30) * 0xbf58476d1ce4e5b9u; n = (n ^ n >> 27) * 0x94d049bb133111ebu; return n ^ n >> 31; }
static u64 draw(void) { return mix(state += 0x9e3779b97f4a7c15u); }
enum { B = 4096 };
static unsigned char *good, *now;
static u64 size, blocks, full[1 << 16], fulls;
static int disk;

// Numbers that break range checks: small ones, the largest, and those around the size of the disk.
static u64 nasty(void) {
    switch (draw() % 10) {
    case 0: return 0; case 1: return draw() % 8; case 2: return -1; case 3: return 0x7fffffff + draw() % 3; case 4: return blocks - 2 + draw() % 4;
    case 5: return draw() % blocks; case 6: return 1u << draw() % 32; case 7: return 0xffff - draw() % 3; case 8: return 0x8000 + draw() % 3; default: return draw();
    }
}
static void put(u64 at, int wide) { u64 v = nasty(); if (at + 8 <= size) memcpy(now + at, &v, wide); }
static u32 get32(u64 at) { u32 v; memcpy(&v, good + at, 4); return v; }
static u64 inode(u64 n) { return (u64)get32(B + 8) * B + (n - 1) * 256; }

static void damage(void) {
    int times = 1 + (draw() % 3 ? draw() % 3 : draw() % 30);
    while (times--) {
        u64 b = full[draw() % fulls] * B;
        switch (draw() % 12) {
        case 0: put(1024 + draw() % 260 * 4, 1 << draw() % 3); break;                    // the superblock
        case 1: put(B + draw() % 16 * 4, 1 << draw() % 3); break;                        // the first group's descriptor
        case 2: case 3: case 4: put(inode(draw() % 60 + 1) + draw() % 40 * 4, 1 << draw() % 3); break; // an inode
        case 5: { u64 i = inode(draw() % 60 + 1) + 40; put(i + draw() % 30 * 2, 2); break; }           // its extents
        case 6: now[b + draw() % B] ^= 1 << draw() % 8; break;                           // a bit anywhere
        case 7: put(b + draw() % 1024 * 4, 4); break;                                    // a word anywhere
        case 8: put(b + draw() % 20 * 2, 2); break;                                      // the head of any block
        case 9: memcpy(now + b, good + full[draw() % fulls] * B, B); break;              // one block in place of another
        case 10: { u64 n = draw() % B; memset(now + b + n, draw() % 3 ? 0 : 0xff, draw() % (B - n) + 1); break; }
        case 11: { u64 a = inode(draw() % 60 + 1), c = inode(draw() % 60 + 1); memcpy(now + a, good + c, 256); break; }
        }
    }
}
static char text[70000];
static int looked;
static void look(const char *p, int depth) {
    struct stat s;
    if (looked++ > 400 || lstat(p, &s)) return;
    if (S_ISLNK(s.st_mode)) (void)!readlink(p, text, sizeof text), stat(p, &s);
    if (S_ISREG(s.st_mode)) {
        int f = open(p, O_RDWR);
        if (f < 0) return;
        for (int i = 0; i < 4; i++) (void)!read(f, text, sizeof text);
        (void)!pread(f, text, 5000, s.st_size - 3000), (void)!pread(f, text, 9000, draw() % (s.st_size + 1));
        if (draw() % 3 == 0) (void)!pwrite(f, text, draw() % 30000, draw() % 3 ? draw() % 200000 : (u64)s.st_size + draw() % 100000);
        if (draw() % 5 == 0) (void)!ftruncate(f, draw() % 2 ? draw() % 100000 : 0);
        if (draw() % 6 == 0) fsync(f);
        close(f);
    }
    if (S_ISDIR(s.st_mode) && depth < 6) {
        DIR *d = opendir(p);
        if (!d) return;
        static char names[7][64][256]; int n = 0;
        struct dirent *e;
        for (int k = 0; k < 3000 && (e = readdir(d)); k++) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && (n < 64 ? n++, 1 : 0)) snprintf(names[depth][n - 1], 256, "%s", e->d_name);
        closedir(d);
        for (int k = 0; k < n; k++) { char q[4096]; if (snprintf(q, sizeof q, "%s/%s", p, names[depth][k]) < (int)sizeof q) look(q, depth + 1); }
        char q[4096], r[4096];
        for (int k = 0; k < 12; k++) {
            snprintf(q, sizeof q, "%s/new name %lu", p, draw() % 30);
            snprintf(r, sizeof r, "%s/%s", p, n && draw() % 2 ? names[depth][draw() % n] : "new name 7");
            switch (draw() % 7) {
            case 0: case 1: { int f = open(q, O_CREAT | O_RDWR, 0644); if (f >= 0) { (void)!write(f, text, draw() % 20000); close(f); } break; }
            case 2: mkdir(q, 0755); break;
            case 3: rename(r, q); break;
            case 4: if (unlink(r)) rmdir(r); break;
            case 5: link(r, q); break;
            case 6: symlink(draw() % 2 ? "short" : "a target that is so long that it does not fit into the inode and needs a block", q); break;
            }
        }
    }
}
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    u64 seconds = argc > 1 ? atol(argv[1]) : 5, seed = argc > 2 ? atol(argv[2]) : 1, first = argc > 3 ? atol(argv[3]) : 0, count = argc > 4 ? atol(argv[4]) : -1;
    mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mkdir("/w", 0755);
    disk = open("/dev/vda", O_RDWR);
    if (disk < 0 || ioctl(disk, _IOR(0x12, 114, size_t), &size)) { puts("no disk"); return 2; }
    blocks = size / B, good = malloc(size), now = malloc(size);
    if (!good || !now || blocks > 1 << 16) { puts("the disk is too big"); return 2; }
    for (u64 at = 0; at < size; at += 1 << 20) if (pread(disk, good + at, 1 << 20, at) != 1 << 20) { puts("can't read the disk"); return 2; }
    for (u64 b = 0; b < blocks; b++) for (int i = 0; i < B; i++) if (good[b * B + i]) { full[fulls++] = b; break; }
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); u64 end = t.tv_sec + seconds, mounted = 0, i;
    for (i = first; i - first < count; i++) {
        clock_gettime(CLOCK_MONOTONIC, &t); if ((u64)t.tv_sec >= end) break;
        state = mix(seed) + i * 1000003;
        printf("round %lu\n", i);
        memcpy(now, good, size), damage();
        for (u64 at = 0; at < size; at += 1 << 20) if (pwrite(disk, now + at, 1 << 20, at) != 1 << 20) { puts("can't write the disk"); return 2; }
        fsync(disk);
        if (mount("/dev/vda", "/w", "ext4", draw() % 8 == 0 ? MS_RDONLY : 0, 0)) continue;
        mounted++, looked = 0, look("/w", 0);
        if (draw() % 2) sync();
        if (umount("/w")) { printf("FAILED to unmount: %s\n", strerror(errno)); return 3; }
    }
    printf("rounds %lu, mounted %lu\n", i - first, mounted);
    tcdrain(1);
    return 0;
}
