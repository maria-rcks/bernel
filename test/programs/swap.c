// Run only as init under test/swap.sh. The guest gets a private scratch disk.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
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

int main(int argc, char **argv) {
    setbuf(stdout, NULL);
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
    int limited = !strcmp(argv[1], "limited"), near = !strcmp(argv[1], "near"), group = limited || near || !strcmp(argv[1], "group");
    child = fork();
    if (!child) {
        if (group) enter_group(limited ? "67108864" : "max");
        if (write_error) failed_writes();
        else if (near) near_limit();
        else if (!strcmp(argv[1], "squeezed")) squeezed(2, 6, 6);
        else if (!strncmp(argv[1], "squeezed", 8)) { int a, b, c; CHECK(sscanf(argv[1] + 8, "%d,%d,%d", &a, &b, &c) == 3); squeezed(a, b, c); }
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
    puts(read_error ? "failed read signalled" : write_error ? "failed writes rolled back" : limited ? "limit kept" : near ? "room under a limit kept" : !strncmp(argv[1], "squeezed", 8) ? "six pages at once" : group ? "group round trip passed" : "swap round trip passed");
    return 0;
}
