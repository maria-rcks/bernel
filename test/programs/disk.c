// Tests of a file system on a real disk, on bernel or Linux. As the first program it mounts /dev/vda at /w itself; with
// a path before the word it works there.
//   disk stress SECONDS PROCESSES SEED   random work by many processes, every byte compared with what it should be
//   disk crash STEPS SEED                steps that each end in a sync, and then a mark behind the file system
//   disk check STEP SEED                 after a power cut: everything up to STEP is there, and no foreign bytes
//   disk together SECONDS PAIRS SEED    one saves a file while another names it: what does the disk say after the next mount
//   disk full SECONDS THREADS SEED        a disk that runs full from several sides: is what was written there after the next mount
//   disk scraps BLOCKS                   files of so many blocks each, when what is free lies in single blocks
//   disk digest                          one line per file, to compare two systems
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
typedef uint64_t u64;
static u64 state;
static u64 mix(u64 n) { n = (n ^ n >> 30) * 0xbf58476d1ce4e5b9u; n = (n ^ n >> 27) * 0x94d049bb133111ebu; return n ^ n >> 31; }
static u64 draw(void) { return mix(state += 0x9e3779b97f4a7c15u); }
static int bad;
#define WRONG(...) do { if (bad++ < 20) { printf("WRONG: " __VA_ARGS__); puts(""); } } while (0)
#define MUST(x) do { if ((long)(x) < 0) { printf("WRONG: %s:%d %s: %s\n", __FILE__, __LINE__, #x, strerror(errno)); tcdrain(1); exit(9); } } while (0)

// ---- files made of words that say who wrote them: 24 bits of step, 40 of a hash of step, file and place
#define SLOTS 24
#define WORDS 40000
static u64 word(u64 step, u64 slot, u64 at) { return step << 40 | mix(step * 1000003 + slot * 7919 + at) >> 24; }
struct file { int exists; u64 words; uint32_t step[WORDS]; uint32_t from[WORDS]; };
static struct file *f;                 // the model: for each word the step that wrote it and as which slot
static u64 buf[WORDS + 8];
static char base[200] = "/w";
static void name(char *to, int slot) { sprintf(to, "%s/d%d/file %d", base, slot % 4, slot); }
static void sync_dir(int slot) { char n[300]; sprintf(n, "%s/d%d", base, slot % 4); int d = open(n, O_RDONLY); MUST(d); MUST(fsync(d)); close(d); }
static void put(int fd, int slot, u64 step, u64 at, u64 n) {
    for (u64 i = 0; i < n; i++) buf[i] = word(step, slot, at + i);
    long r = pwrite(fd, buf, n * 8, at * 8);
    if (r != (long)n * 8) { printf("WRONG: wrote %ld of %lu: %s\n", r, n * 8, strerror(errno)); tcdrain(1); exit(9); }
}
static void model_put(struct file *m, int slot, u64 step, u64 at, u64 n) {
    if (!m->exists) m->exists = 1, m->words = 0;
    for (u64 i = m->words; i < at; i++) m->step[i] = 0;
    for (u64 i = 0; i < n; i++) m->step[at + i] = step, m->from[at + i] = slot;
    if (at + n > m->words) m->words = at + n;
}
// Every way to make a file safe. `syncfs` does it for all of them.
static int safe(int d, u64 step) { return step % 3 ? fsync(d) : syncfs(d); }
// One step. With `real` unset only the model takes it, which is how the checker learns what should be there.
static void step(u64 seed, u64 i, int real, int *a, int *b, int *gone) {
    *gone = -1;
    state = mix(seed) + i * 77777;
    int slot = draw() % SLOTS, other = draw() % SLOTS, what = draw() % 20;
    u64 at = draw() % 4 ? draw() % 300 : draw() % (WORDS / 2), n = 1 + (draw() % 3 ? draw() % 2000 : draw() % (WORDS / 2));
    char p[300], q[300];
    name(p, slot), name(q, other), *a = slot, *b = slot;
    struct file *m = &f[slot];
    if (what < 6 || !m->exists) {           // write in place, or make it
        if (real) { int d = open(p, O_CREAT | O_WRONLY, 0644); MUST(d); put(d, slot, i, at, n); MUST(safe(d, i)); close(d); }
        model_put(m, slot, i, at, n);
    } else if (what < 9) {                                  // replace it as a whole
        if (real) {
            char t[320]; sprintf(t, "%s.new", p);
            int d = open(t, O_CREAT | O_WRONLY | O_TRUNC, 0644); MUST(d); put(d, slot, i, 0, n); MUST(safe(d, i)); close(d);
            MUST(rename(t, p)); sync_dir(slot);
        }
        m->exists = 0, model_put(m, slot, i, 0, n);
    } else if (what < 11) {                                 // cut or grow it
        n = draw() % 2 ? draw() % (m->words + 1) : draw() % (WORDS / 2);
        if (real) { int d = open(p, O_WRONLY); MUST(d); MUST(ftruncate(d, n * 8)); MUST(safe(d, i)); close(d); }
        for (u64 k = m->words; k < n; k++) m->step[k] = 0;
        m->words = n;
    } else if (what < 12) {                                 // append, data only
        if (n > WORDS - m->words) n = WORDS - m->words;
        if (real) { int d = open(p, O_WRONLY); MUST(d); if (n) put(d, slot, i, m->words, n); MUST(fdatasync(d)); close(d); }
        if (n) model_put(m, slot, i, m->words, n);
    } else if (what < 14 && slot != other) {                // delete it, and let another grow into the blocks that frees
        at = f[other].exists ? f[other].words : 0, n = m->words + 512;
        if (n > WORDS - at) n = WORDS - at;
        if (!n) at = 0, n = 1;
        if (real) { MUST(unlink(p)); int d = open(q, O_CREAT | O_WRONLY, 0644); MUST(d); put(d, other, i, at, n); MUST(safe(d, i)); close(d); sync_dir(slot); }
        m->exists = 0, model_put(&f[other], other, i, at, n), *b = other, *gone = slot;
    } else if (what > 15) {                                 // room ahead, a hole, or zeros that keep their room
        int kind = draw() % 3, keep = draw() % 3 == 0;
        if (real) { int d = open(p, O_WRONLY); MUST(d); MUST(fallocate(d, kind == 1 ? 3 : (kind == 2 ? 16 : 0) | keep, at * 8, n * 8)); MUST(safe(d, i)); close(d); }
        u64 end = at + n > m->words && (kind == 1 || keep) ? m->words : at + n;
        for (u64 k = m->words; k < end; k++) m->step[k] = 0;
        if (kind) for (u64 k = at; k < end; k++) m->step[k] = 0;
        if (end > m->words) m->words = end;
    } else if (slot != other && m->exists) {                // move it over another
        if (real) { MUST(rename(p, q)); sync_dir(slot), sync_dir(other); }
        f[other] = *m, m->exists = 0, *b = other;
    }
}
static void setup(void) { for (int i = 0; i < 4; i++) { char n[300]; sprintf(n, "%s/d%d", base, i); if (mkdir(n, 0755) && errno != EEXIST) MUST(-1); } }
static void crash(u64 steps, u64 seed) {
    setup(), sync();
    int disk = open("/dev/vda", O_RDWR); MUST(disk);
    u64 size; MUST(ioctl(disk, _IOR(0x12, 114, size_t), &size));
    static u64 mark[512];
    // A neighbour that never syncs keeps the journal busy.
    int noise = fork();
    // With every other seed one more writes everything back all the time, so what a step waits for is often under way.
    if (!noise && seed % 2 && !fork()) { while (getppid() != 1) sync(), usleep(300); _exit(0); }
    if (!noise) {
        state = seed ^ 99;
        char n[300]; sprintf(n, "%s/noise", base); mkdir(n, 0755);
        for (u64 i = 0;; i++) {
            sprintf(n, "%s/noise/a rather long name for a file %lu", base, draw() % 200);
            if (i % 40 == 0) {              // directories of several blocks come and go, and their blocks become files
                sprintf(n, "%s/noise/dir", base); mkdir(n, 0755);
                for (int k = 0; k < 90; k++) { sprintf(n, "%s/noise/dir/%d a name that is as long as names get when they are meant to fill a block fast %d", base, k, k); int d = open(n, O_CREAT, 0600); if (d >= 0) close(d); }
                for (int k = 0; k < 90; k++) { sprintf(n, "%s/noise/dir/%d a name that is as long as names get when they are meant to fill a block fast %d", base, k, k); unlink(n); }
                sprintf(n, "%s/noise/dir", base); rmdir(n);
            }
            sprintf(n, "%s/noise/a rather long name for a file %lu", base, draw() % 200);
            if (draw() % 3) { int d = open(n, O_CREAT | O_WRONLY, 0644); if (d >= 0) { (void)!pwrite(d, buf, draw() % 30000, draw() % 100000); if (i % 16 == 0) fsync(d); close(d); } } else unlink(n);
            if (i % 8 == 0) usleep(1000);
        }
    }
    for (u64 i = 1; i <= steps; i++) {
        int a, b, gone;
        step(seed, i, 1, &a, &b, &gone);
        mark[0] = 0x6b72616d, mark[1] = i;
        MUST(pwrite(disk, mark, 4096, size - 4096)); MUST(fsync(disk));
    }
    kill(noise, SIGKILL), waitpid(noise, 0, 0);
    printf("steps done %lu\n", steps);
}
// Every word of a file must be 0 or something a step wrote right there.
static int genuine(u64 w, u64 at, u64 last) {
    if (!w) return 1;
    u64 s = w >> 40;
    if (!s || s > last) return 0;
    for (int k = 0; k < SLOTS; k++) if (w == word(s, k, at)) return 1;
    return 0;
}
static int same(struct file *m, u64 words) {
    if (!m->exists || m->words != words) return 0;
    for (u64 i = 0; i < words; i++) if (buf[i] != (m->step[i] ? word(m->step[i], m->from[i], i) : 0)) return 0;
    return 1;
}
static void check(u64 done, u64 seed) {
    int a = -1, b = -1, gone;
    for (u64 i = 1; i <= done; i++) step(seed, i, 0, &a, &b, &gone);
    struct file *before = malloc(sizeof *f * SLOTS); memcpy(before, f, sizeof *f * SLOTS);
    // The step after it may have happened in part, or as a whole.
    step(seed, done + 1, 0, &a, &b, &gone);
    for (int k = 0; k < SLOTS; k++) {
        char p[300]; name(p, k);
        int d = open(p, O_RDONLY);
        long r = -1;
        if (d >= 0) { while ((r = read(d, buf, sizeof buf)) < 0 && errno == EINTR) {} if (r < 0) WRONG("%s: %s", p, strerror(errno)); close(d); if (r < 0) continue; }
        if (done == 0 && d < 0) continue;
        if (k != a && k != b) {
            if (d < 0 ? before[k].exists : !(r % 8 == 0 && same(&before[k], r / 8))) {
                u64 i = 0;
                if (d >= 0) while (i < (u64)r / 8 && i < before[k].words && buf[i] == (before[k].step[i] ? word(before[k].step[i], before[k].from[i], i) : 0)) i++;
                WRONG("after step %lu, %s: %s, size %ld and not %lu, first difference at word %lu: %lx", done, p, d < 0 ? "missing" : "there", r, before[k].exists ? before[k].words * 8 : 0, i, d < 0 ? 0 : buf[i]);
            }
            continue;
        }
        if (k == gone) printf("in the middle of deleting %s: %s\n", p, d < 0 ? "gone" : "there");
        if (d < 0) { if (before[k].exists && f[k].exists) WRONG("step %lu lost %s", done + 1, p); continue; }
        if (!before[k].exists && !f[k].exists) WRONG("%s came from nowhere", p);
        for (long i = 0; i < r / 8; i++) if (!genuine(buf[i], i, done + 1)) { WRONG("%s has foreign bytes at word %ld: %lx", p, i, buf[i]); break; }
        // A file being deleted is whole or gone, whoever has its blocks next.
        if (k == gone && !same(&before[k], r / 8)) WRONG("%s was being deleted after step %lu, and is damaged", p, done);
        // A rename shows the old file or the new one, never something between.
        if (a != b && gone < 0 && !(same(&before[k], r / 8) || same(&f[k], r / 8))) WRONG("%s is neither the old nor the new file after step %lu", p, done);
    }
    printf("check after step %lu: wrong %d\n", done, bad);
}

// ---- stress: each process has files of its own and knows what they hold
static void stress_one(u64 seconds, int me, u64 seed) {
    state = mix(seed * 1000 + me);
    char dir[300], p[340], q[340];
    sprintf(dir, "%s/s%d", base, me); MUST(mkdir(dir, 0755));
    enum { N = 12, MOST = 300000 };
    static char *want[N], *got; static long size[N];
    got = malloc(MOST);
    for (int i = 0; i < N; i++) want[i] = calloc(1, MOST), size[i] = -1;
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    long end = t.tv_sec + seconds; u64 ops = 0;
    for (;; ops++) {
        if (ops % 16 == 0) { clock_gettime(CLOCK_MONOTONIC, &t); if (t.tv_sec >= end) break; }
        int i = draw() % N, j = draw() % N, what = draw() % 23;
        sprintf(p, "%s/f%d", dir, i), sprintf(q, "%s/f%d", dir, j);
        if (size[i] < 0 || what < 7) {
            int d = open(p, O_CREAT | O_RDWR | (what == 0 ? O_TRUNC : 0), 0644); MUST(d);
            if (size[i] < 0 || what == 0) memset(want[i], 0, MOST), size[i] = 0;
            long at = draw() % (draw() % 2 ? MOST / 2 : 9000), n = 1 + draw() % (draw() % 2 ? MOST / 2 - 1 : 6000);
            char c = draw(); for (long k = 0; k < n; k++) want[i][at + k] = c + k * 7 + k / 4096;
            MUST(lseek(d, at, SEEK_SET)); long r = write(d, want[i] + at, n);
            if (r != n) { printf("WRONG: write %ld of %ld %s\n", r, n, strerror(errno)); exit(9); }
            if (at + n > size[i]) size[i] = at + n;
            if (what == 3) MUST(fsync(d));
            close(d);
        } else if (what < 13) {
            struct stat s; MUST(stat(p, &s)); if (s.st_size != size[i]) WRONG("size of %s is %ld, not %ld", p, (long)s.st_size, size[i]);
            int d = open(p, O_RDONLY); MUST(d); long at = draw() % (size[i] + 1), n = draw() % MOST; long r = pread(d, got, n, at), w = n < size[i] - at ? n : size[i] - at; close(d);
            if (r != w || memcmp(got, want[i] + at, w)) { long k = 0; while (k < w && got[k] == want[i][at + k]) k++; WRONG("read of %s at %ld: %ld of %ld, first difference at %ld", p, at, r, w, at + k); }
        } else if (what < 15) {
            long n = draw() % 2 ? draw() % (size[i] + 1) : draw() % MOST; MUST(truncate(p, n));
            if (n < size[i]) memset(want[i] + n, 0, size[i] - n);
            size[i] = n;
        } else if (what > 19) {
            long at = draw() % (MOST / 2), n = 1 + draw() % (draw() % 2 ? MOST / 2 - 1 : 6000), keep = draw() % 2, end = at + n;
            int mode = what == 20 ? keep : what == 21 ? 3 : 16 | keep, d = open(p, O_WRONLY); MUST(d); MUST(fallocate(d, mode, at, n)); close(d);
            if (what != 20) memset(want[i] + at, 0, n);
            if (!(mode & 1) && end > size[i]) size[i] = end;
        } else if (what < 17) { MUST(unlink(p)); size[i] = -1; }
        else if (what < 18 && i != j) { MUST(rename(p, q)); memcpy(want[j], want[i], MOST); size[j] = size[i], size[i] = -1; }
        else if (what == 18) {
            sprintf(q, "%s/sub", dir); MUST(mkdir(q, 0755));
            int k = draw() % 60; for (int x = 0; x < k; x++) { sprintf(q, "%s/sub/%d some name", dir, x); int d = open(q, O_CREAT | O_EXCL, 0600); MUST(d); close(d); }
            sprintf(q, "%s/sub", dir); if (k && !rmdir(q)) WRONG("a full directory went");
            for (int x = 0; x < k; x++) { sprintf(q, "%s/sub/%d some name", dir, x); MUST(unlink(q)); }
            sprintf(q, "%s/sub", dir); MUST(rmdir(q));
        }
    }
    for (int i = 0; i < N; i++) {
        sprintf(p, "%s/f%d", dir, i); int d = open(p, O_RDONLY);
        if ((d >= 0) != (size[i] >= 0)) { WRONG("%s: there %d", p, d >= 0); continue; }
        if (d < 0) continue;
        long r = pread(d, got, MOST, 0); close(d);
        if (r != size[i] || memcmp(got, want[i], r)) WRONG("at the end, %s", p);
    }
    printf("process %d: %lu steps, wrong %d\n", me, ops, bad);
    tcdrain(1), exit(bad ? 9 : 0);
}
// ---- two at the same file. One saves it, the other gives it a second name or another one at the same moment. Both write its
// inode. The name comes at any time while the file is saved. Each file is used once, because any later change would put right what went wrong. In memory all is well in any
// case, so it is looked at after the next mount.
struct one { uint32_t size; uint16_t mode; unsigned char way; };   // way: 0 a second name, 1 another name, 2 a second name that goes again
struct pair { int me, most; double until; u64 seed; int n; unsigned took; _Atomic int go, done; _Atomic unsigned wait; struct one *what; };
static double clock_(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void spin(unsigned ns) { for (double e = clock_() + ns / 1e9; clock_() < e;) ; }
static void pair_name(char *to, int me, char c, int i) { sprintf(to, "%s/t%d/%d/%c%d", base, me, i / 400, c, i); }
static long smaller_(long a, long b) { return a < b ? a : b; }
static void *names_it(void *x) {
    struct pair *p = x; char a[300], b[300];
    for (int i = 0;; i++) {
        int g; while ((g = atomic_load(&p->go)) != i + 1) if (g < 0) return 0; else sched_yield();
        pair_name(a, p->me, 'f', i), pair_name(b, p->me, 'g', i); spin(atomic_load(&p->wait));
        if (p->what[i].way == 1) MUST(rename(a, b)); else { MUST(link(a, b)); if (p->what[i].way == 2) MUST(unlink(b)); }
        atomic_store(&p->done, i + 1);
    }
}
static void *saves_it(void *x) {
    struct pair *p = x; u64 s = p->seed; char a[300], b[20008]; pthread_t t; int i = 0; pthread_create(&t, 0, names_it, p);
    for (; i < p->most && clock_() < p->until; i++) {
        // Every second one only gets another mode. Then its inode is written at once, and not after its bytes.
        u64 w = mix(s += 12345), first = mix(p->me * 1000003ul + i); struct one *o = &p->what[i]; *o = (struct one){i % 2 ? 0 : 1 + w % 20000, 0400 | (w >> 20 & 0277), (w >> 40) % 3};
        pair_name(a, p->me, 'f', i); int d = open(a, O_RDWR); MUST(d);
        if (o->size) { memset(b, 'x', o->size); memcpy(b, &first, o->size < 8 ? o->size : 8); MUST(write(d, b, o->size)); }
        MUST(fchmod(d, o->mode)); // A name takes longer to get to the inode than saving does. So mostly this waits a little, and else the other, longer.
        int late = w >> 50 & 3; atomic_store(&p->wait, late ? 0 : mix(w) % (p->took + 1));
        double t0 = clock_(); atomic_store(&p->go, i + 1); if (late) spin(mix(w) % 6000); MUST(fsync(d)); p->took = (clock_() - t0) * 1e9; while (atomic_load(&p->done) != i + 1) sched_yield(); close(d);
    }
    p->n = i, atomic_store(&p->go, -1); pthread_join(t, 0); return 0;
}
static void pair_check(struct pair *p) {
    for (int i = 0; i < p->n; i++) {
        struct one *o = &p->what[i]; char a[300], b[300]; struct stat s; pair_name(a, p->me, 'f', i), pair_name(b, p->me, 'g', i); const char *at = o->way == 1 ? b : a, *no = o->way == 1 ? a : b;
        if (stat(at, &s)) { WRONG("%s: %s", at, strerror(errno)); continue; }
        if (o->way && !stat(no, &s)) WRONG("%s is still there", no);
        stat(at, &s); if (s.st_size != o->size || (s.st_mode & 0777) != o->mode || (int)s.st_nlink != (o->way ? 1 : 2)) { WRONG("%s: size %ld for %u, mode %o for %o, names %d", at, (long)s.st_size, o->size, s.st_mode & 0777, o->mode, (int)s.st_nlink); continue; }
        char got[8] = {0}; u64 first = mix(p->me * 1000003ul + i); int n = o->size < 8 ? o->size : 8, d = open(at, O_RDONLY); if (d < 0 || read(d, got, n) != n || (n && memcmp(got, &first, n))) WRONG("%s: other bytes", at); close(d);
    }
}
static void together(double seconds, int pairs, u64 seed) {
    struct pair *p = calloc(pairs, sizeof *p); pthread_t t[64]; long all = 0; struct statvfs v; MUST(statvfs(base, &v));
    for (int i = 0; i < pairs; i++) {
        p[i].me = i, p[i].most = smaller_(v.f_ffree * 9 / 10 / pairs, 1000 * seconds), p[i].seed = mix(seed * 64 + i), p[i].what = calloc(p[i].most, sizeof *p[i].what);
        char a[300]; sprintf(a, "%s/t%d", base, i); MUST(mkdir(a, 0755));
        for (int k = 0; k < p[i].most; k++) { if (k % 400 == 0) { sprintf(a, "%s/t%d/%d", base, i, k / 400); MUST(mkdir(a, 0755)); } pair_name(a, i, 'f', k); int d = open(a, O_CREAT | O_EXCL, 0600); MUST(d); close(d); }
    }
    sync();
    for (int i = 0; i < pairs; i++) p[i].until = clock_() + seconds, pthread_create(&t[i], 0, saves_it, &p[i]);
    for (int i = 0; i < pairs; i++) pthread_join(t[i], 0), all += p[i].n;
    MUST(umount("/w")); MUST(mount("/dev/vda", "/w", "ext4", 0, 0));
    for (int i = 0; i < pairs; i++) pair_check(&p[i]);
    printf("together: %ld files, wrong %d\n", all, bad);
}
// ---- a full disk. One file takes all there is and gives a little back. Then each thread makes files, directories and long links, and takes some away again, until the time is over.
// "No space" is a right answer to all of that, but not once `write` has taken the bytes: those are there after the next
// mount. When all is deleted, there is as much room as at the start.
struct kept { unsigned char kind, step; unsigned short blocks; };   // kind: 0 nothing, 1 a file, 2 a directory, 3 a link
struct filler { int me, n; double until; u64 seed; struct kept *k; long full; };
#define KEPT 60000
static void full_name(char *to, int me, int i) { sprintf(to, "%s/full/%d/%d/%d", base, me, i / 500, i); }
static void full_block(char *b, int me, int i, int j) { u64 v = mix(((u64)me << 50) ^ ((u64)i << 20) ^ j); for (int k = 0; k < 512; k++) ((u64 *)b)[k] = v + k; }
static int refused(struct filler *t, int r, const char *what) { if (r >= 0) return 0; if (errno != ENOSPC) WRONG("%s: %s", what, strerror(errno)); t->full++; return 1; }
static void full_away(struct filler *t, int i) { char a[300]; full_name(a, t->me, i); if (t->k[i].kind == 2) MUST(rmdir(a)); else if (t->k[i].kind) MUST(unlink(a)); t->k[i].kind = 0; }
static long big(const char *a) {
    char b[4096]; long n = 0; int d = open(a, O_CREAT | O_RDWR, 0644); MUST(d);
    while (full_block(b, 99, 0, n), write(d, b, 4096) == 4096) n++;
    if (errno != ENOSPC) WRONG("write: %s", strerror(errno));
    n -= n / 8; MUST(ftruncate(d, n * 4096)); close(d); return n;
}
static void big_check(const char *a, long n) {
    char b[4096], c[4096]; long lost = 0; int d = open(a, O_RDONLY); MUST(d);
    for (long i = 0; i < n; i++) { full_block(b, 99, 0, i), memset(c, 0, 4096); if (pread(d, c, 4096, i * 4096) != 4096 || memcmp(b, c, 4096)) lost++; }
    close(d); if (lost) WRONG("%s: %ld of %ld blocks lost", a, lost, n);
}
static void *fills(void *x) {
    struct filler *t = x; u64 s = t->seed; char a[300], b[4096], text[200]; memset(text, 't', 150), text[150] = 0;
    while (t->n < KEPT && clock_() < t->until) {
        u64 w = mix(s += 977); int i = t->n, what = w % 100; struct kept *k = &t->k[i];
        if (i % 500 == 0) { sprintf(a, "%s/full/%d/%d", base, t->me, i / 500); if (access(a, F_OK) && refused(t, mkdir(a, 0755), "mkdir")) { for (int j = 0; j < 20; j++) full_away(t, mix(s += 7) % (i + 1)); continue; } }
        full_name(a, t->me, i);
        if (what < 55) {
            int d = open(a, O_CREAT | O_EXCL | O_RDWR, 0644); if (refused(t, d, "open")) { full_away(t, mix(w) % (i + 1)); continue; }
            int most = w >> 8 & 15 ? 1 + (w >> 16) % 12 : 1 + (w >> 16) % 400; k->kind = 1, k->step = 1 + (w >> 40) % 3;
            for (; k->blocks < most; k->blocks++) { full_block(b, t->me, i, k->blocks); long r = pwrite(d, b, 4096, (long)k->blocks * k->step * 4096); if (refused(t, r, "write")) break; if (r != 4096) { WRONG("write: %ld", r); break; } }
            if (w >> 50 & 1) { k->blocks /= 2; MUST(ftruncate(d, (long)k->blocks * k->step * 4096)); }
            if ((w >> 51) % 8 == 0) MUST(fsync(d));
            close(d), t->n++;
        } else if (what < 75) { if (!refused(t, mkdir(a, 0755), "mkdir")) k->kind = 2; t->n++; }
        else if (what < 80) { if (!refused(t, symlink(text, a), "symlink")) k->kind = 3; t->n++; }
        else if (i) full_away(t, mix(w) % i);
    }
    return 0;
}
static void full_check(struct filler *t) {
    char a[300], b[4096], c[4096]; struct stat s;
    for (int i = 0; i < t->n; i++) {
        struct kept *k = &t->k[i]; full_name(a, t->me, i); int r = lstat(a, &s);
        if (!k->kind) { if (!r) WRONG("%s is there", a); continue; }
        if (r) { WRONG("%s: %s", a, strerror(errno)); continue; }
        if (k->kind != 1) continue;
        int d = open(a, O_RDONLY), lost = 0;
        for (int j = 0; j < k->blocks; j++) { full_block(b, t->me, i, j), memset(c, 0, 4096); if (pread(d, c, 4096, (long)j * k->step * 4096) != 4096 || memcmp(b, c, 4096)) lost++; }
        close(d); if (lost) WRONG("%s: %d of %d blocks lost", a, lost, k->blocks);
    }
}
static void *empties(void *x) { struct filler *t = x; char a[300]; for (int i = 0; i < t->n; i++) full_away(t, i); for (int i = 0; i <= t->n; i += 500) sprintf(a, "%s/full/%d/%d", base, t->me, i / 500), rmdir(a); sprintf(a, "%s/full/%d", base, t->me); MUST(rmdir(a)); return 0; }
static void full(double seconds, int threads, u64 seed) {
    struct filler *t = calloc(threads, sizeof *t); pthread_t p[64]; struct statvfs v, u; char a[300], g[300]; long all = 0, refusals = 0, n; int d = open(base, O_RDONLY);
    MUST(syncfs(d)); MUST(statvfs(base, &v)); sprintf(a, "%s/full", base); MUST(mkdir(a, 0755));
    for (int i = 0; i < threads; i++) { t[i] = (struct filler){i, 0, clock_() + seconds, mix(seed * 64 + i), calloc(KEPT + 1, sizeof(struct kept)), 0}; sprintf(a, "%s/full/%d", base, i); MUST(mkdir(a, 0755)); }
    sprintf(g, "%s/full/big", base); n = big(g);
    for (int i = 0; i < threads; i++) t[i].until = clock_() + seconds, pthread_create(&p[i], 0, fills, &t[i]);
    for (int i = 0; i < threads; i++) pthread_join(p[i], 0), all += t[i].n, refusals += t[i].full;
    if (syncfs(d)) WRONG("syncfs: %s", strerror(errno));
    close(d); MUST(umount("/w")); MUST(mount("/dev/vda", "/w", "ext4", 0, 0));
    big_check(g, n); MUST(unlink(g));
    for (int i = 0; i < threads; i++) full_check(&t[i]);
    for (int i = 0; i < threads; i++) pthread_create(&p[i], 0, empties, &t[i]);
    for (int i = 0; i < threads; i++) pthread_join(p[i], 0);
    sprintf(a, "%s/full", base); MUST(rmdir(a)); d = open(base, O_RDONLY); MUST(syncfs(d)); close(d); MUST(statvfs(base, &u));
    if (u.f_bavail != v.f_bavail || u.f_bfree != v.f_bfree || u.f_ffree != v.f_ffree) WRONG("room at the start %ld blocks, %ld usable, %ld files, at the end %ld, %ld, %ld", (long)v.f_bfree, (long)v.f_bavail, (long)v.f_ffree, (long)u.f_bfree, (long)u.f_bavail, (long)u.f_ffree);
    if (refusals < 10) WRONG("it never ran full");
    printf("full: %ld made, %ld refused, wrong %d\n", all, refusals, bad);
}
// ---- files in scraps. The disk is filled with files of one block, and every second one goes again. Then each block of a new
// file lies alone, and its list of blocks doesn't fit into the inode: those lists must not take what was promised to others.
static void scraps(int blocks) {
    struct filler t = {0, 0, 0, 0, calloc(KEPT + 1, sizeof(struct kept)), 0}; char a[300], b[4096]; int ones, d;
    sprintf(a, "%s/full", base); MUST(mkdir(a, 0755)); sprintf(a, "%s/full/0", base); MUST(mkdir(a, 0755));
    for (int most = 1; most; most = most == 1 ? blocks : 0) {
        for (ones = t.n; t.n < KEPT; ) {
            struct kept *k = &t.k[t.n]; if (t.n % 500 == 0) { sprintf(a, "%s/full/0/%d", base, t.n / 500); if (access(a, F_OK) && mkdir(a, 0755)) break; }
            full_name(a, 0, t.n); if ((d = open(a, O_CREAT | O_EXCL | O_WRONLY, 0644)) < 0) break;
            k->kind = k->step = 1; while (k->blocks < most && (full_block(b, 0, t.n, k->blocks), write(d, b, 4096) == 4096)) k->blocks++;
            close(d), t.n++; if (k->blocks < most) break;
        }
        if (errno != ENOSPC) WRONG("no file more: %s", strerror(errno));
        if (most == 1 && blocks) { sync(); for (int i = 0; i < t.n; i += 2) full_away(&t, i); sync(); }
    }
    d = open(base, O_RDONLY); if (syncfs(d)) WRONG("syncfs: %s", strerror(errno));
    close(d); MUST(umount("/w")); MUST(mount("/dev/vda", "/w", "ext4", 0, 0)); full_check(&t);
    printf("scraps: %d files of one block, then %d of %d, wrong %d\n", ones, t.n - ones, blocks, bad); empties(&t);
}
static void digest(const char *p, int top) {
    struct stat s; MUST(lstat(p, &s));
    u64 h = 14695981039346656037u; static char b[65536]; long r = 0;
    if (S_ISREG(s.st_mode)) { int d = open(p, O_RDONLY); MUST(d); while ((r = read(d, b, sizeof b)) > 0) for (long i = 0; i < r; i++) h = (h ^ (unsigned char)b[i]) * 1099511628211u; if (r < 0) WRONG("%s: %s", p, strerror(errno)); close(d); }
    if (S_ISLNK(s.st_mode)) { r = readlink(p, b, sizeof b); for (long i = 0; i < r; i++) h = (h ^ (unsigned char)b[i]) * 1099511628211u; }
    if (!top) printf("%s %o %ld %ld %lx %ld\n", p + strlen(base), s.st_mode, (long)s.st_nlink, S_ISDIR(s.st_mode) ? 0 : (long)s.st_size, h, s.st_mtim.tv_sec);
    if (!S_ISDIR(s.st_mode)) return;
    struct dirent **l; int n = scandir(p, &l, 0, alphasort);
    if (n < 0) { WRONG("%s: %s", p, strerror(errno)); return; }
    for (int i = 0; i < n; i++) if (strcmp(l[i]->d_name, ".") && strcmp(l[i]->d_name, "..") && strcmp(l[i]->d_name, "lost+found")) { char q[4200]; sprintf(q, "%s/%s", p, l[i]->d_name); digest(q, 0); }
}
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    int own = argc > 1 && argv[1][0] != '/';
    if (!own) { if (argc < 2) return 2; strcpy(base, argv[1]), argv++, argc--; }
    else { mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mkdir("/w", 0755); MUST(mount("/dev/vda", "/w", "ext4", 0, 0)); }
    f = calloc(SLOTS, sizeof *f);
    const char *what = argv[1]; u64 x = argc > 2 ? atol(argv[2]) : 0, y = argc > 3 ? atol(argv[3]) : 0, z = argc > 4 ? atol(argv[4]) : 0;
    if (!strcmp(what, "crash")) { crash(x, y); tcdrain(1); if (own) sleep(1); return 0; }
    if (!strcmp(what, "check")) check(x, y);
    if (!strcmp(what, "full")) full(x, y ? y : 4, z);
    if (!strcmp(what, "scraps")) scraps(x);
    if (!strcmp(what, "together")) together(x, y ? y : 4, z);
    if (!strcmp(what, "stress")) {
        for (u64 i = 0; i < y; i++) if (!fork()) stress_one(x, i, z);
        int s; while (wait(&s) > 0) if (s) bad++;
        printf("stress: wrong %d\n", bad);
        if (own) { MUST(umount("/w")); MUST(mount("/dev/vda", "/w", "ext4", 0, 0)); }
    }
    if (!strcmp(what, "digest") || !strcmp(what, "stress")) digest(base, 1);
    if (own) MUST(umount("/w"));
    printf("done, wrong %d\n", bad);
    tcdrain(1);
    return bad != 0;
}
