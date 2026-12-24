// Damages an ext4 disk in many ways, and does with each what a program might. Nothing it finds there may stop the
// kernel or make it lose memory. Runs as the first program, with the disk to damage as /dev/vda:
//   fuzzdisk SECONDS SEED [first] [count] [aim|only|table]
// With `aim` each round changes exactly one field, to a value chosen to hurt, and gives everything around it the right
// checksum. Without, it changes bytes anywhere, which checksums mostly catch. `only` is `aim` without using the disk
// afterwards, to see what the damage alone looks like to e2fsck. `table` writes broken partition tables instead, and what
// is then written to each partition must be where that partition is and nowhere else.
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
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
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

// ---- one field at a time

// As the disk is once its journal was recovered. Changes are made to this, and go to a block's place and to its last
// copy in the journal.
static unsigned char *view;
static int sums, wide, tag;
static u32 seed_all, seed_log, features_log, crc_table[256], per, group_inodes, inode_size, groups;
static u32 crc(u32 c, const void *p, u64 n) { const unsigned char *b = p; while (n--) c = crc_table[(c ^ *b++) & 255] ^ c >> 8; return c; }
static u32 crc4(u32 c, u32 v) { return crc(c, &v, 4); }
static u32 crc16(u32 c, const unsigned char *b, u64 n) { while (n--) { c ^= *b++; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xa001 : c >> 1; } return c; }
#define L16(p) (*(uint16_t *)(p))
#define L32(p) (*(u32 *)(p))
#define B32(p) __builtin_bswap32(L32(p))
static unsigned char *super(void) { return view + 1024; }
static unsigned char *descriptor(u32 g) { return view + B + g * wide; }
static u64 field48(unsigned char *p, int low, int high) { return L32(p + low) | (wide >= 64 ? (u64)L32(p + high) << 32 : 0); }
static u64 place(u32 n) { u64 at = field48(descriptor((n - 1) / group_inodes), 8, 40) * B + (u64)((n - 1) % group_inodes) * inode_size; return at + inode_size <= size ? at : 0; }
static u32 node_seed(u32 n) { return crc4(crc4(seed_all, n), L32(view + place(n) + 100)); }

// What there is to change: a block and what it holds, with the inode or group it belongs to.
enum { SUPER, GROUPS, BLOCK_MAP, INODE_MAP, INODE, TREE, NAMES, INDEX, ATTRIBUTES, LOG_SUPER, LOG_BLOCK, KINDS };
static const char *const kinds[] = {"superblock", "group", "block map", "inode map", "inode", "tree", "names", "index", "attributes", "journal's superblock", "journal"};
static struct thing { int kind; u32 whose; u64 block; } things[20000];
static int count_of[KINDS], total;
static void thing(int kind, u32 whose, u64 block) { if (total < 20000 && block < blocks) things[total++] = (struct thing){kind, whose, block}, count_of[kind]++; }
static u32 log_block[1 << 14], log_size;
// Of every block the journal holds: its last copy, and the tag that says so.
static struct copy { u32 data, descriptor, at, number; } copies[1 << 16];

static void runs(u32 n, unsigned char *part, int depth, void (*each)(u32, u32, u64)) {
    if (L16(part) != 0xf30a || depth > 5) return;
    for (int i = 0; i < L16(part + 2) && i < 340; i++) {
        unsigned char *e = part + 12 + i * 12;
        if (!L16(part + 6)) { for (int k = 0; k < (L16(e + 4) - 1) % 32768 + 1; k++) each(n, L32(e) + k, L32(e + 8) + k); continue; }
        if (L32(e + 4) < blocks) thing(TREE, n, L32(e + 4)), runs(n, view + (u64)L32(e + 4) * B, depth + 1, each);
    }
}
static void log_run(u32 n, u32 i, u64 b) { if (i < 1 << 14) log_block[i] = b, log_size = i + 1 > log_size ? i + 1 : log_size; }
static void names_run(u32 n, u32 i, u64 b) {
    unsigned char *p = view + b * B;
    thing((L32(view + place(n) + 32) & 0x1000 && (!i || (L16(p + 4) == B && !L32(p)))) ? INDEX : NAMES, n, b);
}
static void nothing_run(u32 n, u32 i, u64 b) {}

static void survey(void) {
    for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0x82f63b78 : c >> 1; crc_table[i] = c; }
    memcpy(view = malloc(size), good, size);
    unsigned char *s = super();
    sums = L32(s + 100) >> 10 & 1, wide = L32(s + 96) & 0x80 ? L16(s + 254) : 32, inode_size = L16(s + 88), per = L32(s + 32), group_inodes = L32(s + 40);
    groups = (blocks + per - 1) / per, seed_all = L32(s + 96) & 0x2000 ? L32(s + 624) : crc(-1, s + 104, 16);
    runs(8, view + place(8) + 40, 0, log_run);
    unsigned char *j = view + (u64)log_block[0] * B;
    features_log = B32(j + 4) == 4 ? B32(j + 40) : 0, seed_log = crc(-1, j + 48, 16), tag = features_log & 16 ? 16 : (features_log & 8 ? 10 : 8) + (features_log & 2 ? 4 : 0);
    // Recover it here too, more trusting than the kernel: this journal is good.
    u32 at = B32(j + 28), number = B32(j + 24), end = B32(j + 16), first = B32(j + 20), seen = 0;
    #define NEXT (at = at + 1 == end ? first : at + 1, seen++)
    while (at && seen < end) {
        unsigned char *b = good + (u64)log_block[at] * B;
        if (B32(b) != 0xc03b3998 || B32(b + 8) != number) break;
        thing(LOG_BLOCK, B32(b + 4), log_block[at]);
        u32 where = log_block[at], kind = B32(b + 4);
        NEXT;
        if (kind == 2) number++;
        if (kind == 1) for (int i = 12, last = 0; !last && i + tag <= B; NEXT) {
            u32 flags = features_log & 16 ? B32(b + i + 4) : B32(b + i + 4) & 0xffff, to = B32(b + i);
            if (to < blocks) { memcpy(view + (u64)to * B, good + (u64)log_block[at] * B, B); if (flags & 1) L32(view + (u64)to * B) = __builtin_bswap32(0xc03b3998); copies[to] = (struct copy){log_block[at], where, i, number}; }
            last = flags & 8, i += tag + (flags & 2 ? 0 : 16);
        }
    }
    thing(SUPER, 0, 0), thing(LOG_SUPER, 0, log_block[0]);
    for (u32 g = 0; g < groups; g++) thing(GROUPS, g, 1 + g * wide / B), thing(BLOCK_MAP, g, field48(descriptor(g), 0, 32)), thing(INODE_MAP, g, field48(descriptor(g), 4, 36));
    for (u32 n = 1; n <= L32(s); n++) {
        unsigned char *i = view + place(n);
        if (!place(n) || !L16(i)) continue;
        // Those that are something else than one of many small files more often.
        int files = L16(i) >> 12 == 8 && L32(i + 4) < 10;
        if (!files || n % 40 == 0) thing(INODE, n, place(n) / B);
        if (L32(i + 104)) thing(ATTRIBUTES, 0, L32(i + 104));
        if (L32(i + 32) & 0x80000) runs(n, i + 40, 0, L16(i) >> 12 == 4 ? names_run : nothing_run);
    }
}

static int width; static unsigned char *spot; static char what[80];
static void field(unsigned char *at, int wide, const char *name, long i) { spot = at, width = wide, snprintf(what, sizeof what, "%s %ld", name, i); }
static u64 value(u64 was) {
    struct thing *t = &things[draw() % total];
    switch (draw() % 16) {
    case 0: return 0; case 1: return 1; case 2: return -1; case 3: return was + 1; case 4: return was - 1; case 5: return was ^ 1ull << draw() % (width * 8); case 6: return was * 2;
    case 7: return blocks - draw() % 3; case 8: return 0x7fffffff; case 9: return draw() % 4; case 10: return log_block[draw() % log_size]; case 11: return 1u << draw() % 16;
    // What belongs to somebody else.
    case 12: case 13: return t->block; case 14: return t->whose; default: return full[draw() % fulls];
    }
}
static int among(const short *list, int n) { return list[draw() % n]; }
#define AMONG(...) ({ static const short l[] = {__VA_ARGS__}; among(l, sizeof l / 2); })

static void seal_group(u32 g) {
    unsigned char *d = descriptor(g); u32 c;
    if (!sums && !(L32(super() + 100) & 0x10)) return;
    L16(d + 30) = 0;
    if (sums) c = crc(crc4(seed_all, g), d, wide);
    else c = crc16(-1u & 0xffff, super() + 104, 16), c = crc16(c, (void *)&g, 4), c = crc16(c, d, 30), c = wide > 32 ? crc16(c, d + 32, wide - 32) : c;
    L16(d + 30) = c;
}
static void seal_inode(u32 n) {
    unsigned char *i = view + place(n); int more = inode_size > 128 && L16(i + 128) >= 4;
    if (!sums) return;
    L16(i + 124) = 0; if (more) L16(i + 130) = 0;
    u32 c = crc(node_seed(n), i, inode_size); L16(i + 124) = c; if (more) L16(i + 130) = c >> 16;
}
// Give a thing its right checksum. `more` is how many blocks or inodes its map now has free that it hadn't.
static void seal(struct thing *t, int more) {
    unsigned char *b = view + t->block * B; u32 g = t->whose, n = t->whose;
    switch (t->kind) {
    case SUPER: b = super(); if (sums) L32(b + 1020) = crc(-1, b, 1020); break;
    case GROUPS: seal_group(g); break;
    case BLOCK_MAP: case INODE_MAP: {
        int k = t->kind == INODE_MAP; u32 c = crc(seed_all, b, (k ? group_inodes : per) / 8); unsigned char *d = descriptor(g);
        // One that was never used has none yet.
        if (sums && !(L16(d + 18) & (k ? 1 : 2))) { L16(d + 24 + k * 2) = c; if (wide >= 64) L16(d + 56 + k * 2) = c >> 16; }
        L16(d + 12 + k * 2) += more;
        seal_group(g); break; }
    case INODE: seal_inode(n); break;
    case TREE: if (sums && L16(b + 4) <= 340) { int e = 12 + L16(b + 4) * 12; L32(b + e) = crc(node_seed(n), b, e); } break;
    case NAMES: if (sums) L32(b + B - 4) = crc(node_seed(n), b, B - 12); break;
    case INDEX: {
        int from = L16(b + 4) == B ? 8 : 32, end = from + L16(b + from) * 8, used = from + L16(b + from + 2) * 8;
        if (sums && end <= B - 8 && used <= B) L32(b + end + 4) = crc4(crc4(crc(node_seed(n), b, used), L32(b + end)), 0); break; }
    case ATTRIBUTES: if (sums) { u64 where = t->block; L32(b + 16) = 0, L32(b + 16) = crc(crc(seed_all, &where, 8), b, B); } break;
    case LOG_SUPER: if (features_log & 24) L32(b + 252) = 0, L32(b + 252) = __builtin_bswap32(crc(-1, b, 1024)); break;
    case LOG_BLOCK: if (features_log & 24) { u32 *sum = (u32 *)(b + (n == 2 ? 16 : B - 4)); *sum = 0, *sum = __builtin_bswap32(crc(seed_log, b, B)); } break;
    }
}
// Nothing changed, so sealing must change nothing: else the kernel would stop at every checksum and this test nothing.
static int seals_right(void) {
    int bad = 0; unsigned char *before = malloc(size); memcpy(before, view, size);
    for (int i = 0; i < total; i++) { seal(&things[i], 0); if (memcmp(before, view, size > 4 * B ? 4 * B : size) || memcmp(before + things[i].block * B, view + things[i].block * B, B)) printf("the checksum of %s %u in block %lu is wrong\n", kinds[things[i].kind], things[i].whose, things[i].block), bad++, memcpy(view, before, size); if (bad > 20) break; }
    free(before); return !bad;
}

static void out(u64 b) {
    memcpy(now + b * B, view + b * B, B);
    struct copy *c = &copies[b];
    if (!c->data) return;
    unsigned char *data = now + (u64)c->data * B, *d = now + (u64)c->descriptor * B;
    memcpy(data, view + b * B, B);
    if (B32(data) == 0xc03b3998) return;
    if (features_log & 24) {
        u32 v = crc(crc4(seed_log, __builtin_bswap32(c->number)), data, B);
        if (features_log & 16) L32(d + c->at + 12) = __builtin_bswap32(v); else L16(d + c->at + 4) = __builtin_bswap16(v);
        L32(d + B - 4) = 0, L32(d + B - 4) = __builtin_bswap32(crc(seed_log, d, B));
    }
}

static void aim(int say) {
    int kind; do kind = draw() % KINDS; while (!count_of[kind]);
    struct thing *t; do t = &things[draw() % total]; while (t->kind != kind);
    unsigned char *b = view + t->block * B, old[B], old2[B]; u32 g = t->whose, n = t->whose; u64 other = t->block;
    memcpy(old, b, B);
    if (kind == BLOCK_MAP || kind == INODE_MAP) other = 1 + g * wide / B;
    memcpy(old2, view + other * B, B);
    if (kind == SUPER) {
        b = super();
        switch (draw() % 4) {
        case 0: field(b + AMONG(56, 58, 60, 88, 90, 206, 254, 348, 350), 2, "2 bytes at", 0); break;
        case 1: field(b + AMONG(252, 253, 372, 373), 1, "a byte at", 0); break;
        default: field(b + AMONG(0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 76, 84, 92, 96, 100, 224, 228, 232, 236, 260, 336, 340, 344, 352, 592, 596, 624), 4, "4 bytes at", 0);
        }
        snprintf(what + strlen(what) - 1, 9, "%ld", spot - b);
    } else if (kind == GROUPS) { int i = draw() % (wide / 2); i = i == 15 ? 9 : i; field(descriptor(g) + i * 2, 2, "2 bytes at", i * 2); }
    else if (kind == BLOCK_MAP || kind == INODE_MAP) { int i = draw() % 3 ? draw() % (per / 8) : draw() % 16; field(b + i, 1 << draw() % 4, "bits from", i * 8L); }
    else if (kind == INODE) {
        b = view + place(n);
        if (draw() % 2) { int i = draw() % 15 * 4; field(b + 40 + i, draw() % 2 ? 4 : 2, "its tree at", i); } else { int i = draw() % 78 * 2; field(b + i, i % 4 || draw() % 2 ? 2 : 4, "at", i); }
    } else if (kind == TREE) { int i = draw() % 3 ? 12 + draw() % (L16(b + 2) + 1) * 12 + draw() % 6 * 2 : draw() % 6 * 2; field(b + i, draw() % 2 ? 4 : 2, "at", i); }
    else if (kind == NAMES) {
        int at = 0, turns = draw() % 90; while (turns-- && L16(b + at + 4) && at + L16(b + at + 4) < B - 12) at += L16(b + at + 4);
        switch (draw() % 5) { case 0: field(b + at, 4, "inode at", at); break; case 1: field(b + at + 4, 2, "length at", at); break; case 2: field(b + at + 6, 1, "name's length at", at); break; case 3: field(b + at + 7, 1, "kind at", at); break; default: field(b + at + 8 + draw() % 4, 1, "a letter at", at); }
    } else if (kind == INDEX) {
        int from = L16(b + 4) == B ? 8 : 32, pairs = L16(b + from + 2), i = draw() % (pairs + 1) * 8;
        switch (draw() % 4) { case 0: field(b + 24 + draw() % 8, 1, "head", 0); break; case 1: field(b + from + draw() % 2 * 2, 2, "counts", 0); break; case 2: field(b + from + i, 4, "hash", i / 8); break; default: field(b + from + i + 4, 4, "block", i / 8); }
    } else if (kind == ATTRIBUTES) { int i = draw() % 16 * 4; field(b + i, 4, "at", i); }
    else if (kind == LOG_SUPER) { int i = draw() % 24 * 4; field(b + i, 4, "at", i); }
    else { int i = draw() % 40 * 4; field(b + i, 4, "at", i); }
    u64 was = 0, v; memcpy(&was, spot, width), v = value(was);
    if ((kind == LOG_SUPER || kind == LOG_BLOCK) && draw() % 4) v = width == 4 ? __builtin_bswap32(value(__builtin_bswap32(was))) : v;
    if ((kind == BLOCK_MAP || kind == INODE_MAP) && draw() % 2) v = draw() % 2 ? 0 : was & v;
    memcpy(spot, &v, width);
    if (say) printf("  %s of %u, block %lu, %s: %lx becomes %lx, %d bytes\n", kinds[kind], t->whose, t->block, what, was, (u64)(width == 8 ? v : v & (1ull << width * 8) - 1), width);
    // Every other time the counts of a group go with its map.
    seal(t, draw() % 2 ? __builtin_popcountll(was) - __builtin_popcountll(width == 8 ? v : v & (1ull << width * 8) - 1) : 0);
    out(t->block); if (other != t->block) out(other);
    memcpy(view + t->block * B, old, B), memcpy(view + other * B, old2, B);
}

static char text[70000];
// 256 pages, and then nothing: a write from near the end stops after some of them.
static char *holed(void) { static char *m; if (!m) m = mmap(0, 300 * B, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), memset(m, 'h', 256 * B), munmap(m + 256 * B, 44 * B); return m; }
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
        if (draw() % 60 == 0) { u64 k = draw() % 3 ? 64 * (draw() % 4) + draw() % 3 : draw() % 256; (void)!pwrite(f, holed() + (256 - k) * B, (k + 20) * B, draw() % 2 ? draw() % 5000 * B : draw() % 200000); }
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
// ---- partition tables

static u32 crc_ieee(const unsigned char *b, u64 n) { u32 c = -1; while (n--) { c ^= *b++; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xedb88320 : c >> 1; } return ~c; }
static u64 sector(void) { u64 all = size / 512; switch (draw() % 9) { case 0: return 0; case 1: return all - draw() % 9; case 2: return all + draw() % 9; case 3: return -1 - draw() % 3; case 4: return 1ull << draw() % 64; case 5: return draw() % 70; default: return draw() % (all / 8) * 8; } }
static void old_table(u64 at, int extended) {
    unsigned char *b = now + at * 512;
    if (at >= size / 512) return;
    memset(b, 0, 512), L16(b + 510) = draw() % 20 ? 0xaa55 : draw();
    for (int i = 0; i < 4; i++) {
        unsigned char *e = b + 446 + i * 16;
        if (draw() % 3 == 0) continue;
        e[0] = draw() % 30 ? draw() % 2 * 128 : draw(), e[4] = draw() % 3 ? 0x83 : extended ? (int[]){5, 15, 133}[draw() % 3] : draw() % 40 ? 0x83 : 0xee;
        L32(e + 8) = sector(), L32(e + 12) = draw() % 3 ? draw() % 8192 : sector();
        if (extended && e[4] != 0x83 && draw() % 4) { u64 next = 64 + draw() % (size / 512 - 64); L32(e + 8) = at ? next - at : next; if (draw() % 8) old_table(next, 1); }
    }
}
static void new_table(void) {
    u64 unit = draw() % 8 ? 512 : 4096, all = size / unit; int wide = draw() % 6 ? 128 : 128 << draw() % 5, count = draw() % 3 ? 128 : 1 + draw() % 200;
    old_table(0, 0), now[450] = 0xee, now[446] = now[462] = now[478] = now[494] = 0, L16(now + 510) = 0xaa55;
    for (int copy = 0; copy < 2; copy++) {
        u64 bytes = (u64)count * wide, at = copy ? all - 1 : 1, table = copy ? all - 1 - (bytes + unit - 1) / unit : 2; unsigned char *h = now + at * unit, *t = now + table * unit;
        memset(h, 0, unit), memset(t, 0, bytes), memcpy(h, "EFI PART\0\0\1\0\\\0\0", 16);
        for (int i = 0; i < count && i < 20; i++) if (draw() % 2) { unsigned char *e = t + i * wide; u64 a = sector() / (unit / 512), z = draw() % 3 ? a + draw() % 2000 : sector(); memset(e, 7, 32), memcpy(e + 32, &a, 8), memcpy(e + 40, &z, 8); }
        u64 v[] = {at, copy ? 1 : all - 1, 34, all - 34}; memcpy(h + 24, v, 32), memcpy(h + 72, &table, 8), L32(h + 80) = count, L32(h + 84) = wide, L32(h + 88) = crc_ieee(t, bytes);
        // Then one field that is wrong.
        if (draw() % 2) { width = draw() % 2 ? 4 : 8; int k = (int[]){8, 12, 24, 32, 40, 48, 72, 80, 84, 88}[draw() % 10]; u64 was = 0, n; memcpy(&was, h + k, 4), n = draw() % 2 ? sector() : was + draw() % 3 - 1; memcpy(h + k, &n, width); }
        L32(h + 16) = 0; u32 len = L32(h + 12); L32(h + 16) = draw() % 20 ? crc_ieee(h, len > unit ? unit : len) : 1;
    }
}
// Write to the start, the end and past the end of every partition, and find it again on the whole disk.
static int parts_right(void) {
    static unsigned char mark[B], *whole; char name[20]; struct { u64 size; int mine; } parts[16]; int bad = 0, n;
    if (!whole) whole = malloc(size);
    for (n = 1; n < 16; n++) {
        snprintf(name, sizeof name, "/dev/vda%d", n); int f = open(name, O_RDWR); parts[n].size = 0, parts[n].mine = 0;
        if (f < 0) continue;
        ioctl(f, _IOR(0x12, 114, size_t), &parts[n].size); u64 last = parts[n].size / B;
        // Alone on the disk with its marks, since partitions may overlap.
        for (u64 at = 0; at < size; at += 1 << 20) if (pwrite(disk, now + at, 1 << 20, at) != 1 << 20) return puts("FAILED to write"), 0;
        fsync(disk);
        u64 places[] = {0, last - 1, last, last + 1, last + 1000000, 1ull << 50};
        for (int k = 0; k < 6; k++) { memset(mark, 0xa0 + k, B), memcpy(mark, "a mark", 6); long w = pwrite(f, mark, B, places[k] * B); if (k > 1 && w > 0 || k == 0 && last && w != B) printf("FAILED: partition %d of %lu bytes, write at %lu gives %ld\n", n, parts[n].size, places[k], w), bad++; }
        fsync(f), close(f), ioctl(disk, _IO(0x12, 97));
        close(disk), disk = open("/dev/vda", O_RDWR);
        for (u64 at = 0; at < size; at += 1 << 20) if (pread(disk, whole + at, 1 << 20, at) != 1 << 20) return puts("FAILED to read"), 0;
        long from = -1, to = -1, changed = 0;
        for (u64 at = 0; at < size; at += 512) if (memcmp(whole + at, now + at, 512)) { changed++; if (!memcmp(whole + at, "a mark", 6)) { if (whole[at + 9] == 0xa0) from = at; if (whole[at + 9] == 0xa1) to = at; } }
        long want = last > 1 ? 16 : last == 1 ? 8 : 0;
        if (last == 1) from = to;
        if (changed != want || last && (to < 0 || to - from != (long)(last - 1) * B)) printf("FAILED: partition %d of %lu bytes, %ld sectors changed, from %ld to %ld\n", n, parts[n].size, changed, from, to), bad++;
        parts[n].mine = 1;
    }
    for (n = 1; n < 16; n++) looked += parts[n].mine;
    return !bad;
}
static int tables(u64 seconds, u64 seed, u64 first, u64 count) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); u64 end = t.tv_sec + seconds, i;
    for (i = first; i - first < count; i++) {
        clock_gettime(CLOCK_MONOTONIC, &t); if ((u64)t.tv_sec >= end) break;
        state = mix(seed) + i * 1000003; printf("round %lu\n", i);
        for (u64 at = 0; at < size; at += 8) *(u64 *)(now + at) = at * 0x9e3779b97f4a7c15u;
        if (draw() % 2) new_table(); else old_table(0, 1);
        for (u64 at = 0; at < size; at += 1 << 20) pwrite(disk, now + at, 1 << 20, at);
        if (fsync(disk) || ioctl(disk, _IO(0x12, 95))) { printf("FAILED to read the table again: %s\n", strerror(errno)); return 5; }
        if (!parts_right()) return 6;
    }
    printf("rounds %lu, mounted %d\n", i - first, looked), tcdrain(1);
    return 0;
}

// Make directories split and shrink: what a wrong index or map hurts most.
static void crowd(const char *dir, int names) {
    char q[4096];
    for (int i = 0; i < names; i++) { snprintf(q, sizeof q, "%s/one of a crowd that needs room %d", dir, i); int f = open(q, O_CREAT | O_WRONLY, 0600); if (f >= 0) { if (i % 8 == 0) (void)!write(f, text, 9000); close(f); } else if (errno == EROFS) return; }
    for (int i = 0; i < names; i += 1 + (names & 1)) snprintf(q, sizeof q, "%s/one of a crowd that needs room %d", dir, i), unlink(q);
}
static void clear(const char *p, int depth) {
    struct stat s; struct dirent *e; DIR *d;
    if (looked++ > 3000 || lstat(p, &s)) return;
    if (S_ISDIR(s.st_mode) && depth < 12 && (d = opendir(p))) {
        for (int k = 0; k < 1500 && (e = readdir(d)); k++) { char q[4096]; if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && snprintf(q, sizeof q, "%s/%s", p, e->d_name) < (int)sizeof q) clear(q, depth + 1); }
        closedir(d);
    }
    if (unlink(p)) rmdir(p);
}

int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    u64 seconds = argc > 1 ? atol(argv[1]) : 5, seed = argc > 2 ? atol(argv[2]) : 1, first = argc > 3 ? atol(argv[3]) : 0, count = argc > 4 ? atol(argv[4]) : -1; int aims = argc > 5;
    mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mkdir("/w", 0755);
    disk = open("/dev/vda", O_RDWR);
    if (disk < 0 || ioctl(disk, _IOR(0x12, 114, size_t), &size)) { puts("no disk"); return 2; }
    blocks = size / B, good = malloc(size), now = malloc(size);
    if (!good || !now || blocks > 1 << 16) { puts("the disk is too big"); return 2; }
    if (aims && !strcmp(argv[5], "table")) return tables(seconds, seed, first, count);
    for (u64 at = 0; at < size; at += 1 << 20) if (pread(disk, good + at, 1 << 20, at) != 1 << 20) { puts("can't read the disk"); return 2; }
    for (u64 b = 0; b < blocks; b++) for (int i = 0; i < B; i++) if (good[b * B + i]) { full[fulls++] = b; break; }
    if (aims && (survey(), !seals_right())) { puts("FAILED: checksums"); return 4; }
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); u64 end = t.tv_sec + seconds, mounted = 0, sumless = 0, i;
    for (i = first; i - first < count; i++) {
        clock_gettime(CLOCK_MONOTONIC, &t); if ((u64)t.tv_sec >= end) break;
        state = mix(seed) + i * 1000003;
        printf("round %lu\n", i);
        memcpy(now, good, size); if (aims) aim(1); else damage();
        for (u64 at = 0; at < size; at += 1 << 20) if (pwrite(disk, now + at, 1 << 20, at) != 1 << 20) { puts("can't write the disk"); return 2; }
        fsync(disk);
        if (aims && !strcmp(argv[5], "only")) continue;
        if (mount("/dev/vda", "/w", "ext4", draw() % 8 == 0 ? MS_RDONLY : 0, 0)) { if (errno == EBADMSG) sumless++; continue; }
        // Two at once also, so that one changes what another trusts.
        int two = draw() % 4 == 0 ? fork() : -1, way = draw() % 4;
        if (!two) state += 99;
        mounted++, looked = 0, look("/w", 0);
        if (way == 1) crowd(access("/w/many", F_OK) ? "/w/moved" : "/w/many", 300 + draw() % 200);
        if (way == 2) looked = 0, clear("/w", 0);
        if (!two) _exit(0);
        if (two > 0) while (waitpid(two, 0, 0) != two && errno == EINTR) {}
        if (draw() % 2) sync();
        if (umount("/w")) { printf("FAILED to unmount: %s\n", strerror(errno)); return 3; }
    }
    printf("rounds %lu, mounted %lu, stopped by a checksum %lu\n", i - first, mounted, sumless);
    tcdrain(1);
    return 0;
}
