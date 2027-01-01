// Run only as init under test/swap.sh. The guest gets a private scratch disk.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/swap.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/sysinfo.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define DISK "/dev/vda"
#define PAGE 4096
#define PAGES (144 * 256)
#define CHECK(x) do { if (!(x)) { printf("failed at %d: %s (%s)\n", __LINE__, #x, strerror(errno)); exit(1); } } while (0)

static long field(const char *path, const char *key) {
    FILE *f = fopen(path, "r");
    CHECK(f);
    char line[256], name[64];
    long value;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%63s %ld", name, &value) == 2 && !strcmp(name, key)) {
            fclose(f);
            return value;
        }
    }
    CHECK(0);
}

static void wait_ok(pid_t child) {
    int status;
    CHECK(child > 0 && waitpid(child, &status, 0) == child && status == 0);
}

static unsigned char resident[PAGES];
static uint64_t word(size_t i) { return (i + 1) * UINT64_C(0x9e3779b97f4a7c15); }

// Keep a writable translation hot on another thread as reclaim passes it.
static atomic_int stop, running;
static void *change(void *arg) {
    volatile uint64_t *v = arg;
    uint64_t n = *v;
    atomic_store(&running, 1);
    do {
        *v = ++n;
        CHECK(*v == n);
    } while (!atomic_load(&stop));
    *v = word(512);
    return NULL;
}

static void failed_writes(void) {
    // Reach the reclaim watermark but leave space for the kernel even if no write succeeds.
    size_t size = (field("/proc/meminfo", "MemFree:") - 2048) * 1024;
    uint64_t *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    CHECK(p != MAP_FAILED);
    for (size_t i = 0; i < size / 8; i++) p[i] = word(i);
    CHECK(field("/proc/meminfo", "MemFree:") < 4096);
    CHECK(!field("/proc/vmstat", "pswpout"));
    CHECK(!field("/proc/self/status", "VmSwap:"));
    for (size_t i = 0; i < size / 8; i++) CHECK(p[i] == word(i));
    CHECK(!munmap(p, size));
}

static void pressure(int reading_error) {
    size_t size = PAGES * PAGE;
    uint64_t *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    CHECK(p != MAP_FAILED);
    CHECK(!mlock(p, PAGE));
    size_t split = 96 * 1024 * 1024 / 8;
    for (size_t i = 0; i < split; i++) p[i] = word(i);
    pthread_t t;
    if (!reading_error) {
        CHECK(!pthread_create(&t, NULL, change, p + 512));
        while (!atomic_load(&running)) sched_yield();
    }
    for (size_t i = split; i < size / 8; i++) p[i] = word(i);
    if (reading_error) {
        for (size_t i = 0; i < size / 8; i++) CHECK(p[i] == word(i));
        CHECK(0);
    }
    atomic_store(&stop, 1);
    CHECK(!pthread_join(t, NULL));
    CHECK(field("/proc/vmstat", "pswpout") > 0);
    CHECK(field("/proc/self/status", "VmSwap:") > 0);
    CHECK(field("/proc/meminfo", "SwapFree:") < field("/proc/meminfo", "SwapTotal:"));
    CHECK(swapoff(DISK) == -1 && errno == EBUSY);
    CHECK(!mincore(p, size, resident) && resident[0]);
    size_t cold = 1;
    while (cold < PAGES && resident[cold]) cold++;
    CHECK(cold < PAGES);
    CHECK(!munlock(p, PAGE));
    void *dest = mmap(NULL, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(dest != MAP_FAILED);
    CHECK(mremap(p, size, size, MREMAP_FIXED | MREMAP_MAYMOVE, dest) == dest);
    p = dest;
    uint64_t *q = p + cold * (PAGE / 8);
    CHECK(!mprotect(q, PAGE, PROT_NONE) && !mprotect(q, PAGE, PROT_READ | PROT_WRITE));
    pid_t child = fork();
    if (!child) {
        CHECK(*q == word(q - p));
        *q = 17;
        CHECK(p[0] == word(0));
        p[0] = 23;
        // Force private copies of shared tables and drop some entries without reading them.
        CHECK(!madvise(p + 512, 8 * 1024 * 1024, MADV_DONTNEED));
        CHECK(p[512] == 0);
        CHECK(!munmap(p, size));
        _exit(0);
    }
    wait_ok(child);
    CHECK(*q == word(q - p));
    for (size_t i = size / 8; i; i--) CHECK(p[i - 1] == word(i - 1));
    CHECK(field("/proc/vmstat", "pswpin") > 0);
    CHECK(!munmap(p, size));
}

// Pages that were read back and not changed go again without being written. One changed by the program, by the kernel for
// it, by another process or after a fork must be written, and nobody may see another's or an old page.
#define MANY (120 * 256)
static uint32_t turn[MANY];
static uint64_t mark(size_t i) { return word(i) + turn[i] * UINT64_C(0x100000001b3); }
static void all_right(const uint64_t *p) {
    for (size_t i = 0; i < MANY; i++) CHECK(p[i * 512] == mark(i) && p[i * 512 + 511] == ~mark(i));
}
static void kept(void) {
    size_t size = (size_t)MANY * PAGE;
    uint64_t *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    CHECK(p != MAP_FAILED);
    for (size_t i = 0; i < MANY; i++) p[i * 512] = mark(i), p[i * 512 + 511] = ~mark(i);
    // Each page is written once at most, and after some rounds nothing is.
    long in, out, all = field("/proc/vmstat", "pswpout");
    int quiet = 0, rounds = 0;
    while (quiet < 3) {
        in = field("/proc/vmstat", "pswpin"), out = field("/proc/vmstat", "pswpout");
        all_right(p);
        in = field("/proc/vmstat", "pswpin") - in, out = field("/proc/vmstat", "pswpout") - out;
        quiet = in > 1024 && !out ? quiet + 1 : 0;
        CHECK(++rounds < 200);
    }
    CHECK(field("/proc/meminfo", "SwapCached:") > 0);
    printf("(after %d rounds nothing is written, %ld pages before, %ld read in the last)\n", rounds, field("/proc/vmstat", "pswpout") - all, in);
    int pair[2];
    CHECK(!pipe(pair));
    for (int round = 0; round < 6; round++) {
        for (size_t i = round; i < MANY; i += 7 + round) {
            // Read it first, so that it is one the disk still has.
            CHECK(p[i * 512] == mark(i));
            turn[i]++;
            uint64_t a = mark(i), b = ~a;
            if (i % 4 == 0) p[i * 512] = a, p[i * 512 + 511] = b;
            else if (i % 4 == 1) {
                CHECK(write(pair[1], &a, 8) == 8 && read(pair[0], p + i * 512, 8) == 8);
                CHECK(write(pair[1], &b, 8) == 8 && read(pair[0], p + i * 512 + 511, 8) == 8);
            } else if (i % 4 == 2) {
                struct iovec from[2] = {{&a, 8}, {&b, 8}}, to[2] = {{p + i * 512, 8}, {p + i * 512 + 511, 8}};
                CHECK(syscall(SYS_process_vm_writev, getpid(), from, 2, to, 2, 0) == 16);
            } else {
                // Rights that come and go must not hide a change either.
                CHECK(!mprotect(p + i * 512, PAGE, PROT_READ) && !mprotect(p + i * 512, PAGE, PROT_READ | PROT_WRITE));
                p[i * 512] = a, p[i * 512 + 511] = b;
            }
        }
        all_right(p);
        if (round == 2 || round == 4) {
            pid_t child = fork();
            if (!child) {
                for (size_t i = 0; i < MANY; i += 5) turn[i] += 1000, p[i * 512] = mark(i), p[i * 512 + 511] = ~mark(i);
                all_right(p);
                _exit(0);
            }
            for (size_t i = 3; i < MANY; i += 9) turn[i]++, p[i * 512] = mark(i), p[i * 512 + 511] = ~mark(i);
            all_right(p);
            wait_ok(child);
            all_right(p);
        }
    }
    // Half goes, and its slots are used by something else.
    CHECK(!munmap(p + MANY / 2 * 512, size / 2));
    uint64_t *q = mmap(NULL, size / 2, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    CHECK(q != MAP_FAILED);
    for (size_t i = 0; i < MANY / 2; i++) { CHECK(!q[i * 512]); q[i * 512] = ~word(i + 7777777); }
    for (int n = 0; n < 2; n++) for (size_t i = 0; i < MANY / 2; i++) CHECK(p[i * 512] == mark(i) && p[i * 512 + 511] == ~mark(i) && q[i * 512] == ~word(i + 7777777));
    CHECK(!munmap(q, size / 2));
    // A few that are in memory and on the disk don't keep the swap disk from being given back.
    CHECK(!munmap(p + 4096 * 512, size / 2 - 4096 * PAGE));
    for (int n = 0; n < 2; n++) for (size_t i = 0; i < 4096; i++) CHECK(p[i * 512] == mark(i));
    for (size_t i = 0; i < MANY; i++) CHECK(turn[i] < 2000);
    CHECK(field("/proc/self/status", "VmSwap:") == 0 && field("/proc/meminfo", "SwapFree:") < field("/proc/meminfo", "SwapTotal:"));
    CHECK(!swapoff(DISK));
    for (size_t i = 0; i < 4096; i++) { CHECK(p[i * 512] == mark(i)); turn[i]++, p[i * 512] = mark(i), p[i * 512 + 511] = ~mark(i); }
    for (size_t i = 0; i < 4096; i++) CHECK(p[i * 512] == mark(i) && p[i * 512 + 511] == ~mark(i));
    CHECK(!swapon(DISK, 0) && !munmap(p, 4096 * PAGE) && !close(pair[0]) && !close(pair[1]));
    puts("unchanged pages stay on the disk");
}

#define GROUP "/sys/fs/cgroup"
static void put(const char *path, const char *text) {
    int fd = open(path, O_WRONLY);
    CHECK(fd >= 0 && write(fd, text, strlen(text)) == (ssize_t)strlen(text) && !close(fd));
}

// Services run in groups. `max` is the limit of the one above the child's own.
static void enter_group(const char *max) {
    mkdir("/sys", 0755), mkdir("/sys/fs", 0755), mkdir(GROUP, 0755);
    CHECK(!mount("cgroup2", GROUP, "cgroup2", 0, NULL));
    put(GROUP "/cgroup.subtree_control", "+memory");
    CHECK(!mkdir(GROUP "/a", 0755));
    put(GROUP "/a/memory.max", max);
    put(GROUP "/a/cgroup.subtree_control", "+memory");
    CHECK(!mkdir(GROUP "/a/b", 0755));
    put(GROUP "/a/b/cgroup.procs", "0");
}

static long group_bytes(void) {
    long n = -1;
    FILE *f = fopen(GROUP "/a/memory.current", "r");
    CHECK(f && fscanf(f, "%ld", &n) == 1 && !fclose(f));
    return n;
}

// A group near its limit reads swapped pages, going forward. Reading more than it asked for would use up what is left.
static void near_limit(void) {
    size_t size = 64 << 20, more = 100 << 20;
    // The later one lies lower, and goes to the disk first.
    char *q = mmap(NULL, more, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    uint64_t *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    CHECK(p != MAP_FAILED && q != MAP_FAILED);
    for (size_t i = 0; i < size / 8; i += 512) p[i] = word(i);
    memset(q, 1, more);
    CHECK(!munmap(q, more) && field("/proc/self/status", "VmSwap:") > 16384);
    CHECK(!mincore(p, size, resident));
    size_t cold = 0;
    for (size_t n = 0; n < 1024; cold++) { CHECK(cold < size / PAGE); n = resident[cold] ? 0 : n + 1; }
    cold -= 1024;
    char text[32];
    sprintf(text, "%ld", group_bytes() + 512 * 1024);
    put(GROUP "/a/memory.max", text);
    for (size_t i = cold; i < cold + 256; i += 32) CHECK(p[i * 512] == word(i * 512));
    q = mmap(NULL, 256 * 1024, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    CHECK(q != MAP_FAILED);
    memset(q, 1, 256 * 1024);
    put(GROUP "/a/memory.max", "max");
    for (size_t i = 0; i < size / 8; i += 512) CHECK(p[i] == word(i));
}

// Another process has nearly all memory and sleeps. Some with many threads need six pages for one instruction: itself, what
// it reads and what it writes, each across the edge of a page. Fetching one must not push out the others for ever.
#define SETS 48
#define SET (8 * PAGE)
static atomic_int out_of_time;
struct greedy { pthread_t t; int me; long rounds; };
static void *moves(void *arg) {
    struct greedy *g = arg;
    unsigned char *m = mmap(NULL, SETS * SET, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    CHECK(m != MAP_FAILED);
    for (int i = 0; i < SETS; i++) {
        unsigned char *s = m + i * SET;
        // movsq and ret, from the last byte of the first page on. The source is around the edge of two others.
        memcpy(s + PAGE - 1, "\x48\xa5\xc3", 3);
        uint64_t v = word(g->me * 1000 + i);
        memcpy(s + 3 * PAGE - 4, &v, 8);
    }
    for (; !atomic_load(&out_of_time); g->rounds++) for (int i = 0; i < SETS; i++) {
        unsigned char *s = m + i * SET, *from = s + 3 * PAGE - 4, *to = s + 5 * PAGE - 4;
        uint64_t v = word(g->me * 1000 + i), w;
        __asm__ volatile("sub $128, %%rsp; call *%2; add $128, %%rsp" : "+S"(from), "+D"(to) : "r"(s + PAGE - 1) : "memory", "cc");
        memcpy(&w, s + 5 * PAGE - 4, 8);
        CHECK(w == v);
        memset(s + 5 * PAGE - 4, 0, 8);
        if (atomic_load(&out_of_time) && g->rounds) break;
    }
    return NULL;
}
static void squeezed(int processes, int threads, int seconds) {
    size_t n = (field("/proc/meminfo", "MemFree:") / 4 + 18 * 256), k = 0; uint64_t s = 99;
    uint64_t *p = mmap(NULL, n * PAGE, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    CHECK(p != MAP_FAILED);
    for (size_t i = 0; i < n; i++) p[i * 512] = word(i);
    for (; k < 60000; k++) { s ^= s << 13, s ^= s >> 7, s ^= s << 17; CHECK(p[s % n * 512] == word(s % n)); }
    long least = 1l << 60; int pipes[2];
    CHECK(!pipe(pipes));
    for (int i = 0; i < processes; i++) if (!fork()) {
        static struct greedy g[256]; long low = 1l << 60;
        CHECK(!munmap(p, n * PAGE));
        for (int j = 0; j < threads; j++) { g[j].me = i * 256 + j; CHECK(!pthread_create(&g[j].t, NULL, moves, &g[j])); }
        // Calls that need the stack and the heap at once, too.
        for (time_t end = time(NULL) + seconds; time(NULL) < end; usleep(20000)) CHECK(field("/proc/meminfo", "MemFree:") > 0);
        atomic_store(&out_of_time, 1);
        for (int j = 0; j < threads; j++) { CHECK(!pthread_join(g[j].t, NULL)); if (g[j].rounds < low) low = g[j].rounds; }
        CHECK(write(pipes[1], &low, 8) == 8);
        _exit(0);
    }
    for (int i = 0; i < processes; i++) { long low; close(i ? -1 : pipes[1]); CHECK(read(pipes[0], &low, 8) == 8); if (low < least) least = low; }
    for (int i = 0; i < processes; i++) { int status; CHECK(wait(&status) > 0 && !status); }
    printf("(%d with %d threads, the slowest did %ld rounds)\n", processes, threads, least);
    for (size_t i = 0; i < n; i++) CHECK(p[i * 512] == word(i));
}

// ---- copies on the disk of what is in memory too must never keep anybody from memory

#define MOST (135 * 256)
static uint64_t draw(uint64_t *s) { *s ^= *s << 13; *s ^= *s >> 7; *s ^= *s << 17; return *s; }
static uint64_t *much(void) {
    uint64_t *p = mmap(NULL, (size_t)MOST * PAGE, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    CHECK(p != MAP_FAILED);
    for (size_t i = 0; i < MOST; i++) p[i * 512] = word(i), p[i * 512 + 511] = ~word(i);
    return p;
}
// Read at random until many are kept, or on another kernel for a while.
static int any;
static void read_much(uint64_t *p) {
    uint64_t s = 99;
    for (int n = 0; field("/proc/meminfo", "SwapCached:") < 20480 && !(any && n == 60); n++) {
        CHECK(n < 400);
        for (int k = 0; k < 1000; k++) { size_t i = draw(&s) % MOST; CHECK(p[i * 512] == word(i) && p[i * 512 + 511] == ~word(i)); }
    }
}
static void takes(size_t pages) {
    uint64_t *q = mmap(NULL, pages * PAGE, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    CHECK(q != MAP_FAILED);
    for (size_t i = 0; i < pages; i++) {
        q[i * 512] = ~word(i);
        // Calls need memory of the kernel's own meanwhile.
        if (i % 64 == 0) CHECK(field("/proc/meminfo", "MemFree:") > 0);
    }
    for (size_t i = 0; i < pages; i++) CHECK(q[i * 512] == ~word(i));
    CHECK(!munmap(q, pages * PAGE));
}

// One process has read much back and sleeps, or needs more itself: what is free, on the disk as well, must do for it.
static void crowd(void) {
    uint64_t *p = much();
    read_much(p);
    printf("(kept %ld KiB, free %ld and %ld)\n", field("/proc/meminfo", "SwapCached:"), field("/proc/meminfo", "MemFree:"), field("/proc/meminfo", "SwapFree:"));
    pid_t child = fork();
    if (!child) { CHECK(!munmap(p, (size_t)MOST * PAGE)); takes(64 * 256); _exit(0); }
    wait_ok(child);
    puts("(another had room)");
    read_much(p);
    takes(60 * 256);
    puts("(and itself)");
    for (size_t i = 0; i < MOST; i++) CHECK(p[i * 512] == word(i) && p[i * 512 + 511] == ~word(i));
}

// Threads read much and change a little, while others come, take memory and go. So slots are taken from pages all the time.
static uint64_t *shared_; static uint32_t times[MOST]; static atomic_int over; static atomic_long looks, changes;
static uint64_t said(size_t i) { return word(i) + times[i] * UINT64_C(0x100000001b3); }
static void *reads(void *arg) {
    size_t me = (size_t)arg; uint64_t s = me * 977 + 5;
    while (!atomic_load(&over)) for (int k = 0; k < 500; k++) {
        size_t i = draw(&s) % (MOST / 4) * 4 + me; uint64_t *v = shared_ + i * 512;
        CHECK(v[0] == said(i) && v[511] == ~said(i));
        looks++;
        if (draw(&s) % 64 == 0) times[i]++, v[0] = said(i), v[511] = ~said(i), changes++;
    }
    return NULL;
}
static void contend(int seconds) {
    pthread_t t[4]; long most = 0; time_t end = time(NULL) + seconds; int n = 0;
    shared_ = much();
    for (size_t i = 0; i < 4; i++) CHECK(!pthread_create(&t[i], NULL, reads, (void *)i));
    for (; time(NULL) < end; n++) {
        for (int k = 0; k < 10; k++) { usleep(100000); long now = field("/proc/meminfo", "SwapCached:"); if (now > most) most = now; }
        if (n % 2 == 0) { pid_t child = fork(); if (!child) { atomic_store(&over, 1); CHECK(!munmap(shared_, (size_t)MOST * PAGE)); takes(24 * 256); _exit(0); } wait_ok(child); } else takes(24 * 256);
    }
    atomic_store(&over, 1);
    for (int i = 0; i < 4; i++) CHECK(!pthread_join(t[i], NULL));
    for (size_t i = 0; i < MOST; i++) CHECK(shared_[i * 512] == said(i) && shared_[i * 512 + 511] == ~said(i));
    printf("(%d came and went, %ld looks, %ld changes, at most %ld KiB kept)\n", n, atomic_load(&looks), atomic_load(&changes), most);
    CHECK(any || most > 16384);
}

// Pages of a group with a limit are never put back, so copies of them would only take up room.
static void limited_back(void) {
    uint64_t *p = much();
    CHECK(field("/proc/self/status", "VmSwap:") > 16384);
    CHECK(!munmap(p + 80 * 256 * 512, (size_t)(MOST - 80 * 256) * PAGE));
    put(GROUP "/a/memory.max", "104857600");
    for (int n = 0; n < 2; n++) for (size_t i = 0; i < 80 * 256; i++) CHECK(p[i * 512] == word(i) && p[i * 512 + 511] == ~word(i));
    CHECK(!field("/proc/self/status", "VmSwap:") && !field("/proc/meminfo", "SwapCached:"));
    CHECK(field("/proc/meminfo", "SwapFree:") == field("/proc/meminfo", "SwapTotal:"));
}

// The disk is full, and some memory is free. A group with a limit gets what it may have, also of what was on the disk before
// it joined. Who wants more ends, and nobody else.
#define MIB ((size_t)1 << 20)
#define BLOCKS 256
static void full(void) {
    static uint64_t *block[BLOCKS]; static unsigned char here[256], cold[BLOCKS]; int n = 0, gone = 0, away = 0;
    for (; field("/proc/meminfo", "SwapFree:") > 64; n++) {
        CHECK(n < BLOCKS && (block[n] = mmap(NULL, MIB, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0)) != MAP_FAILED);
        for (size_t i = 0; i < 256; i++) block[n][i * 512] = word(n * 256 + i);
    }
    for (int i = 0; i < n; i++) {
        int in = 0;
        CHECK(!mincore(block[i], MIB, here));
        for (int j = 0; j < 256; j++) in += here[j] & 1;
        if (in == 256 && gone < 32) { CHECK(!munmap(block[i], MIB)); block[i] = NULL, gone++; }
        else if (!in) cold[i] = 1, away++;
    }
    printf("(%d MiB, %d of them only on the disk, %ld KiB of it free, %ld KiB of memory)\n", n - gone, away, field("/proc/meminfo", "SwapFree:"), field("/proc/meminfo", "MemFree:"));
    CHECK(gone == 32 && away > 16);
    for (int kind = 0; kind < 3; kind++) {
        pid_t child = fork();
        if (!child) {
            if (!kind) enter_group("16777216"); else if (kind == 1) put(GROUP "/a/b/cgroup.procs", "0");
            for (int i = 0, seen = 0; i < n && seen < 6; i++) if (cold[i]) { seen++; for (size_t j = 0; j < 256; j++) { CHECK(block[i][j * 512] == word(i * 256 + j)); if (j % 2) block[i][j * 512] = 1; } }
            takes((kind == 1 ? 24 : 6) * 256);
            _exit(0);
        }
        int status;
        CHECK(child > 0 && waitpid(child, &status, 0) == child);
        CHECK(kind == 1 ? WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL : !status);
        CHECK(group_bytes() < 2 * 1024 * 1024);
    }
    for (int i = 0; i < n; i++) if (block[i]) for (size_t j = 0; j < 256; j++) CHECK(block[i][j * 512] == word(i * 256 + j));
}

// No disk at all, and the rest of the memory is full of a file. A program that needs it gets it.
static void filesonly(void) {
    static char buffer[1 << 16]; int fd = open("/dev/vdb", O_RDONLY);
    CHECK(fd >= 0 && !swapoff(DISK));
    for (int n = 0; n < 2; n++) { CHECK(!lseek(fd, 0, SEEK_SET)); while (read(fd, buffer, sizeof buffer) > 0) ; }
    printf("(%ld KiB cached, %ld free)\n", field("/proc/meminfo", "Cached:"), field("/proc/meminfo", "MemFree:"));
    takes(80 * 256);
    CHECK(!swapon(DISK, 0));
}

// The same for everything else that takes memory of the kernel. Before each the cache is full again. Each takes much more than is free.
static void refill(int fd) { static char b[1 << 16]; for (int n = 0; n < 2; n++) { CHECK(!lseek(fd, 0, SEEK_SET)); while (read(fd, b, sizeof b) > 0) ; } }
static void fill_pipes(void) { static char b[1 << 16]; for (int i = 0; i < 400; i++) { int p[2]; CHECK(!pipe(p) && write(p[1], b, sizeof b) == sizeof b); } }
static void fill_unix(void) { static char b[1 << 15]; for (int i = 0; i < 300; i++) { int p[2]; CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, p)); for (int k = 0; k < 3; k++) CHECK(send(p[1], b, sizeof b, MSG_DONTWAIT) == sizeof b); } }
static void fill_tcp(void) {
    static char b[1 << 15]; struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)}; socklen_t n = sizeof a; int l = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(l >= 0 && !bind(l, (void *)&a, sizeof a) && !listen(l, 64) && !getsockname(l, (void *)&a, &n));
    for (int i = 0; i < 300; i++) { int c = socket(AF_INET, SOCK_STREAM, 0), s; CHECK(c >= 0 && !connect(c, (void *)&a, sizeof a) && (s = accept(l, 0, 0)) >= 0); for (int k = 0; k < 3; k++) CHECK(send(c, b, sizeof b, 0) == sizeof b); }
}
static void fill_tables(void) { char *p = mmap(NULL, 6ul << 30, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); CHECK(p != MAP_FAILED); for (size_t i = 0; i < 3072; i++) p[i << 21] = 1; for (size_t i = 0; i < 3072; i++) CHECK(p[i << 21] == 1); }
static void fill_forks(void) {
    // Each child needs tables of its own, and copies of what it changes.
    size_t n = 12 * 256; uint64_t *p = mmap(NULL, n * PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); int w[2]; char c; CHECK(p != MAP_FAILED && !pipe(w));
    for (size_t i = 0; i < n; i++) p[i * 512] = word(i);
    pid_t k[60]; for (int i = 0; i < 60; i++) { k[i] = fork(); CHECK(k[i] >= 0); if (!k[i]) { close(w[1]); for (size_t j = i; j < n; j += 16) { CHECK(p[j * 512] == word(j)); p[j * 512] = 7; } _exit(read(w[0], &c, 1)); } }
    close(w[1]); for (int i = 0; i < 60; i++) wait_ok(k[i]);
}
static void fill_execs(void) {
    static char long_[120000]; char *v[10]; memset(long_, 'x', sizeof long_ - 1); int w[2]; char c; CHECK(!pipe(w));
    v[0] = "probe", v[1] = "waits"; for (int i = 2; i < 9; i++) v[i] = long_; v[9] = NULL;
    pid_t k[40]; for (int i = 0; i < 40; i++) { int up[2]; CHECK(!pipe(up)); k[i] = fork(); CHECK(k[i] >= 0); if (!k[i]) { dup2(w[0], 0), dup2(up[1], 1), close(w[1]), close(up[0]), close(up[1]); execv("/probe", v); _exit(9); } close(up[1]); CHECK(read(up[0], &c, 1) == 1); close(up[0]); }
    close(w[1]); for (int i = 0; i < 40; i++) wait_ok(k[i]);
}
static void fill_shared(void) { char *p = mmap(NULL, 48 << 20, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); CHECK(p != MAP_FAILED); pid_t k = fork(); CHECK(k >= 0); if (!k) { for (size_t i = 0; i < 48 << 20; i += PAGE) p[i] = 3; _exit(0); } wait_ok(k); for (size_t i = 0; i < 48 << 20; i += PAGE) CHECK(p[i] == 3); }
static void fill_file(const char *name, size_t mib) { static uint64_t b[8192]; int f = open(name, O_RDWR | O_CREAT, 0600); CHECK(f >= 0); for (size_t i = 0; i < mib * 16; i++) { b[0] = word(i); CHECK(write(f, b, sizeof b) == sizeof b); } for (size_t i = 0; i < mib * 16; i++) CHECK(pread(f, b, 8, i * sizeof b) == 8 && b[0] == word(i)); close(f); }
static void fill_tmpfs(void) { mkdir("/t", 0755); CHECK(!mount("t", "/t", "tmpfs", 0, "size=64m")); fill_file("/t/f", 48); CHECK(!umount("/t")); }
// Much of a file is changed and not written yet when a program wants memory. Nothing of that may be lost.
static void fill_changed(void) { fill_file("/dev/vdb", 64); takes(70 * 256); static uint64_t b[8192]; int f = open("/dev/vdb", O_RDONLY); for (size_t i = 0; i < 64 * 16; i++) CHECK(pread(f, b, 8, i * sizeof b) == 8 && b[0] == word(i)); close(f); }
// One call each that needs much more than is free, after it has begun.
#define AT_ONCE ((size_t)64 << 20)
static char *untouched(int more) { char *p = mmap(NULL, AT_ONCE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | more, -1, 0); CHECK(p != MAP_FAILED); return p; }
static void all_there(char *p) { static unsigned char in[AT_ONCE / PAGE]; CHECK(!mincore(p, AT_ONCE, in)); for (size_t i = 0; i < sizeof in; i++) CHECK(in[i] & 1); }
// bernel takes `MAP_POPULATE` and fills the pages when they are touched. This call fills them at once.
static void once_populate(void) { char *p = untouched(MAP_POPULATE); CHECK(!madvise(p, AT_ONCE, 23)); all_there(p); }
static void once_mlock(void) { char *p = untouched(0); CHECK(!mlock(p, AT_ONCE)); all_there(p); }
static void once_read(void) { char *p = untouched(0); int f = open("/dev/vdb", O_RDONLY), z = open("/dev/zero", O_RDONLY); CHECK(f >= 0); CHECK(read(f, p, AT_ONCE) == (ssize_t)AT_ONCE); all_there(p); if (z >= 0) { munmap(p, AT_ONCE); p = untouched(0); CHECK(read(z, p, AT_ONCE) == (ssize_t)AT_ONCE); all_there(p); } }
#define VECTORS 32
#define ENOUGH ((size_t)24 << 20)
static char big_[1 << 20];
static ssize_t in_one(int f) { struct iovec v[VECTORS]; for (int i = 0; i < VECTORS; i++) v[i].iov_base = big_, v[i].iov_len = sizeof big_; return writev(f, v, VECTORS); }
static void once_pipe(void) {
    size_t all = 0; for (int i = 0; i < 20; i++) { int p[2]; CHECK(!pipe2(p, O_NONBLOCK)); for (int n = 21; n > 15 && fcntl(p[1], F_SETPIPE_SZ, 1 << n) < 0; n--) ; ssize_t n = in_one(p[1]); CHECK(n > 0 && n == fcntl(p[1], F_GETPIPE_SZ)); all += n; }
    CHECK(all >= (size_t)20 << 20);
}
static void once_socket(int kind) {
    int i = 0; size_t all = 0; for (; all < ENOUGH; i++) { int p[2], size = 4 << 20; CHECK(!socketpair(AF_UNIX, kind, 0, p)); setsockopt(p[1], SOL_SOCKET, SO_SNDBUFFORCE, &size, sizeof size), setsockopt(p[0], SOL_SOCKET, SO_RCVBUFFORCE, &size, sizeof size), fcntl(p[1], F_SETFL, O_NONBLOCK); ssize_t n = in_one(p[1]); CHECK(n >= 8 << 20); all += n; }
    printf("(one call each put %zu KiB into %d sockets)\n", all >> 10, i);
}
static void once_stream(void) { once_socket(SOCK_STREAM); }
static void once_tcp(void) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)}; socklen_t n = sizeof a; int l = socket(AF_INET, SOCK_STREAM, 0), size = 4 << 20; size_t all = 0;
    setsockopt(l, SOL_SOCKET, SO_RCVBUFFORCE, &size, sizeof size); CHECK(l >= 0 && !bind(l, (void *)&a, sizeof a) && !listen(l, 64) && !getsockname(l, (void *)&a, &n));
    int i = 0; for (; all < ENOUGH; i++) { int c = socket(AF_INET, SOCK_STREAM, 0); setsockopt(c, SOL_SOCKET, SO_SNDBUFFORCE, &size, sizeof size); CHECK(c >= 0 && !connect(c, (void *)&a, sizeof a) && accept(l, 0, 0) >= 0); fcntl(c, F_SETFL, O_NONBLOCK); ssize_t k = in_one(c); CHECK(k >= 8 << 20); all += k; }
    printf("(one call each put %zu KiB into %d connections)\n", all >> 10, i);
}
// 16 that begin at the same time, each with one large call. None may fail because the others were faster.
static void together(void) {
    int w[2]; char c; pid_t k[16]; CHECK(!pipe(w));
    for (int i = 0; i < 16; i++) { k[i] = fork(); CHECK(k[i] >= 0); if (!k[i]) {
        close(w[1]); CHECK(!read(w[0], &c, 1));
        if (i % 4 == 0) CHECK(mmap(NULL, 4 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE, -1, 0) != MAP_FAILED);
        else if (i % 4 == 1) { int p[2]; CHECK(!pipe2(p, O_NONBLOCK)); for (int n = 21; n > 15 && fcntl(p[1], F_SETPIPE_SZ, 1 << n) < 0; n--) ; CHECK(in_one(p[1]) == fcntl(p[1], F_GETPIPE_SZ)); }
        else if (i % 4 == 2) { for (int j = 0; j < 4; j++) { int p[2], size = 1 << 20; CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, p)); setsockopt(p[1], SOL_SOCKET, SO_SNDBUFFORCE, &size, sizeof size), fcntl(p[1], F_SETFL, O_NONBLOCK); CHECK(in_one(p[1]) > 0); } }
        else { char *p = mmap(NULL, 1ul << 30, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); CHECK(p != MAP_FAILED); for (size_t j = 0; j < 512; j++) p[j << 21] = 1; }
        _exit(0); } }
    usleep(50000), close(w[0]), close(w[1]); for (int i = 0; i < 16; i++) wait_ok(k[i]);
}
static void ways(void) {
    struct { const char *name; void (*run)(void); } all[] = {{"pipes", fill_pipes}, {"unix sockets", fill_unix}, {"tcp", fill_tcp}, {"tables", fill_tables}, {"forks", fill_forks}, {"new programs", fill_execs}, {"shared memory", fill_shared}, {"tmpfs", fill_tmpfs}, {"changed files", fill_changed},
        {"one populate", once_populate}, {"one mlock", once_mlock}, {"one read", once_read}, {"one writev to a pipe", once_pipe}, {"one writev to a unix socket", once_stream}, {"one writev to tcp", once_tcp}, {"16 at once", together}};
    struct rlimit r = {4096, 4096}; int fd = open("/dev/vdb", O_RDONLY), bad = 0; CHECK(fd >= 0 && !swapoff(DISK) && !setrlimit(RLIMIT_NOFILE, &r));
    // In memory from the start, or its own faults would make room in the middle of a call.
    memset(big_, 1, sizeof big_);
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        refill(fd); long cached = field("/proc/meminfo", "Cached:"), before = field("/proc/meminfo", "MemFree:");
        pid_t k = fork(); CHECK(k >= 0); if (!k) { all[i].run(); _exit(0); }
        int s; CHECK(waitpid(k, &s, 0) == k); if (s) bad++;
        printf("(%s: %s, %ld KiB cached before, %ld free, %ld cached after)\n", all[i].name, s ? "FAILED" : "fine", cached, before, field("/proc/meminfo", "Cached:"));
    }
    CHECK(!bad && !swapon(DISK, 0));
}

// Nothing is only on the disk, and threads change pages that are there as well. So slots are on their way back while the disk
// is given up, and that must do.
#define LEFT (32 * 256)
static uint64_t *left; static atomic_int ready, go; static int writers;
static void *leaves(void *arg) {
    atomic_fetch_add(&ready, 1);
    while (!atomic_load(&go)) ;
    // Not in order: the first ones may all be without a copy on the disk.
    for (size_t i = (size_t)arg; i < LEFT; i += writers) left[i * 1237 % LEFT * 512] ^= 1;
    return NULL;
}
static void leave(int rounds) {
    writers = sysconf(_SC_NPROCESSORS_ONLN) - 1; if (writers < 1) writers = 1; if (writers > 15) writers = 15;
    // Low, because who looks for pages to put away begins there.
    CHECK((left = mmap((void *)0x10000000, LEFT * PAGE, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0)) != MAP_FAILED);
    for (size_t i = 0; i < LEFT; i++) left[i * 512] = word(i);
    long least = 1l << 60; int busy = 0;
    for (int n = 0; n < rounds; n++) {
        for (int k = 0; k < 9; k++) {
            int away = 0;
            takes(100 * 256);
            CHECK(!mincore(left, LEFT * PAGE, resident));
            for (size_t i = 0; i < LEFT; i++) away += !resident[i];
            if (away > 2048) break;
        }
        do for (size_t i = 0; i < LEFT; i++) CHECK(left[i * 512] == (word(i) ^ (n & 1))); while (field("/proc/self/status", "VmSwap:"));
        long kept = field("/proc/meminfo", "SwapCached:"); if (kept < least) least = kept;
        pthread_t t[15];
        atomic_store(&ready, 0), atomic_store(&go, 0);
        for (long i = 0; i < writers; i++) CHECK(!pthread_create(&t[i], NULL, leaves, (void *)i));
        while (atomic_load(&ready) < writers) sched_yield();
        atomic_store(&go, 1);
        for (volatile int i = 0; i < n * 20000; i++) ;
        if (swapoff(DISK)) { CHECK(errno == EBUSY); busy++; } else CHECK(!swapon(DISK, 0));
        for (int i = 0; i < writers; i++) CHECK(!pthread_join(t[i], NULL));
    }
    for (size_t i = 0; i < LEFT; i++) CHECK(left[i * 512] == (word(i) ^ (rounds & 1)));
    printf("(%d rounds, %d threads, at least %ld KiB kept, %d times busy)\n", rounds, writers, least, busy);
    CHECK(least > 1024 && !busy);
}

// Some places of the disk can't be read. Who wants a page from there gets an error each time, and never something else.
// The others around it are fine.
static __thread sigjmp_buf out; static atomic_uchar bad[PAGES]; static uint64_t *some;
static void broken(int n) { (void)n; siglongjmp(out, 1); }
static void *sees(void *arg) {
    uint64_t s = (size_t)arg * 977 + 5;
    for (size_t k = 0; k < PAGES / 2 + PAGES / 32; k++) {
        volatile size_t i = k < PAGES / 2 ? (k + (size_t)arg * 4096) % PAGES : draw(&s) % PAGES;
        if (sigsetjmp(out, 1)) { atomic_store(&bad[i], 1); continue; }
        uint64_t a = ((volatile uint64_t *)some)[i * 512], b = ((volatile uint64_t *)some)[i * 512 + 511];
        CHECK(a == word(i) && b == ~word(i) && !atomic_load(&bad[i]));
    }
    return NULL;
}
static void broken_reads(void) {
    struct sigaction sa = {.sa_handler = broken}; pthread_t t[8]; int pair[2], n = 0;
    CHECK((some = mmap(NULL, (size_t)PAGES * PAGE, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0)) != MAP_FAILED);
    for (size_t i = 0; i < PAGES; i++) some[i * 512] = word(i), some[i * 512 + 511] = ~word(i);
    CHECK(!sigaction(SIGBUS, &sa, NULL) && !pipe(pair));
    for (long i = 0; i < 8; i++) CHECK(!pthread_create(&t[i], NULL, sees, (void *)i));
    for (int i = 0; i < 8; i++) CHECK(!pthread_join(t[i], NULL));
    for (size_t i = 0; i < PAGES; i++) if (atomic_load(&bad[i])) {
        n++;
        CHECK(write(pair[1], some + i * 512, 8) == -1 && errno == EFAULT);
        if (!sigsetjmp(out, 1)) { some[i * 512] = 5; CHECK(0); }
        CHECK(mmap(some + i * 512, PAGE, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE | MAP_FIXED, -1, 0) != MAP_FAILED && !some[i * 512]);
        some[i * 512] = word(i);
    }
    printf("(%d pages were lost)\n", n);
    CHECK(n > 0 && n <= 3);
}

int main(int argc, char **argv) {
    setbuf(stdout, NULL);
    // One of those that [[fill_execs]] starts.
    if (argc > 2 && !strcmp(argv[1], "waits")) { char c = 1; return write(1, &c, 1) != 1 || read(0, &c, 1); }
    mkdir("/dev", 0755);
    mkdir("/proc", 0755);
    CHECK(!mount("dev", "/dev", "devtmpfs", 0, NULL));
    CHECK(!mount("proc", "/proc", "proc", 0, NULL));
    if (argc > 1 && !strcmp(argv[1], "bad")) {
        CHECK(swapon(DISK, 0) == -1 && errno == EINVAL);
        CHECK(field("/proc/meminfo", "SwapTotal:") == 0);
        puts("header refused");
        return 0;
    }
    pid_t child = fork();
    if (!child) {
        CHECK(!setuid(1000));
        CHECK(swapon(DISK, 0) == -1 && errno == EPERM);
        _exit(0);
    }
    wait_ok(child);
    int fd = open(DISK, O_RDONLY);
    CHECK(fd >= 0 && swapon(DISK, 0) == -1 && errno == EBUSY);
    close(fd);
    CHECK(!swapon(DISK, 0));
    CHECK(swapon(DISK, 0) == -1 && errno == EBUSY);
    CHECK(open(DISK, O_RDWR) == -1 && errno == EBUSY);
    CHECK(mount(DISK, "/proc", "ext4", 0, NULL) == -1 && errno == EBUSY);
    long total = field("/proc/meminfo", "SwapTotal:");
    struct sysinfo s;
    CHECK(total > 0 && !sysinfo(&s) && s.totalswap == (unsigned long)total * 1024 && s.freeswap == s.totalswap);
    CHECK(argc == 2);
    int read_error = !strcmp(argv[1], "read"), write_error = !strcmp(argv[1], "write");
    int limited = !strcmp(argv[1], "limited"), near = !strcmp(argv[1], "near"), back = !strcmp(argv[1], "back"), group = limited || near || back || !strcmp(argv[1], "group");
    child = fork();
    if (!child) {
        if (group) enter_group(limited ? "67108864" : "max");
        if (write_error) failed_writes();
        else if (near) near_limit();
        else if (!strcmp(argv[1], "squeezed")) squeezed(2, 6, 6);
        else if (!strncmp(argv[1], "squeezed", 8)) { int a, b, c; CHECK(sscanf(argv[1] + 8, "%d,%d,%d", &a, &b, &c) == 3); squeezed(a, b, c); }
        else if (back) limited_back();
        else if (!strcmp(argv[1], "kept")) kept();
        else if (!strcmp(argv[1], "full")) full();
        else if (!strcmp(argv[1], "filesonly")) filesonly();
        else if (!strcmp(argv[1], "ways")) ways();
        else if (!strcmp(argv[1], "broken")) broken_reads();
        else if (!strncmp(argv[1], "leave", 5)) leave(atoi(argv[1] + 5));
        else if (!strcmp(argv[1], "crowd")) crowd();
        else if (!strcmp(argv[1], "crowd-any")) any = 1, crowd();
        else if (!strncmp(argv[1], "contend", 7)) contend(atoi(argv[1] + 7));
        else pressure(read_error);
        _exit(0);
    }
    if (read_error) {
        int status;
        CHECK(child > 0 && waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGBUS);
    } else if (limited) {
        // The limit ends it. Going to the disk would only hide what it uses.
        int status;
        CHECK(child > 0 && waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);
        CHECK(!field("/proc/vmstat", "pswpout"));
    } else wait_ok(child);
    // What went to the disk and came back is paid for once, and nothing is left when the program has ended.
    if (group) CHECK(group_bytes() < 2 * 1024 * 1024);
    CHECK(field("/proc/meminfo", "SwapFree:") == total);
    CHECK(!swapoff(DISK));
    CHECK(field("/proc/meminfo", "SwapTotal:") == 0);
    CHECK(!swapon(DISK, 0) && !swapoff(DISK));
    puts(!strcmp(argv[1], "ways") ? "files go for everything that needs memory" : !strcmp(argv[1], "filesonly") ? "files go without a disk" : *argv[1] == 'f' ? "a group with a limit beside a full disk" : !strcmp(argv[1], "broken") ? "only what was lost is an error" : *argv[1] == 'l' && argv[1][1] == 'e' ? "the disk goes while pages change" : read_error ? "failed read signalled" : write_error ? "failed writes rolled back" : limited ? "limit kept" : near ? "room under a limit kept" : !strncmp(argv[1], "squeezed", 8) ? "six pages at once" : back ? "a group with a limit keeps no copies" : *argv[1] == 'c' ? "copies make room" : group ? "group round trip passed" : "swap round trip passed");
    return 0;
}
