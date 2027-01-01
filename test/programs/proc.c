// /proc: what is the same on every kernel is printed, the rest only checked for its shape. Prints the same on Linux.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/times.h>
#include <sys/vfs.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static char text[1 << 20];
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static long slurp(const char *path) {
    int f = open(path, O_RDONLY); long all = 0, n;
    if (f < 0) { text[0] = 0; return -1; }
    while ((n = read(f, text + all, sizeof text - 1 - all)) > 0) all += n;
    int e = errno; close(f), errno = e, text[all] = 0;
    return n < 0 ? -1 : all;
}
static void show(const char *path) { long n = slurp(path); if (n < 0) say(path, n); else { for (long i = 0; i < n; i++) if (!text[i]) text[i] = '|'; printf("%s: %s%s", path, text, n && text[n - 1] == '\n' ? "" : "\n"); } }
static void links(const char *path) { char b[4096]; long n = readlink(path, b, sizeof b - 1); if (n < 0) { say(path, n); return; } b[n] = 0; char *p = strchr(b, '['); if (p && (p[1] >= '0' && p[1] <= '9')) strcpy(p, "[a number]"); printf("%s -> %s\n", path, b); }
static char *line(const char *key) { char *p = text; for (;;) { if (!strncmp(p, key, strlen(key))) { static char l[512]; snprintf(l, sizeof l, "%.*s", (int)strcspn(p, "\n"), p); return l; } p = strchr(p, '\n'); if (!p) return "missing"; p++; } }
static int has(const char *dir, const char *name) { DIR *d = opendir(dir); struct dirent *e; int n = 0; if (!d) return -1; while ((e = readdir(d))) n += !strcmp(e->d_name, name); closedir(d); return n; }
// Until the processor time itself has gone by, or much too long.
static void work(int ms) { struct timespec a, b; int n = 0; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &a); do { for (volatile int i = 0; i < 1000000; i++) {} clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &b); } while ((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000 < ms && n++ < 20000); }
static void spin(int ms) { clock_t end = clock(); struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); do clock_gettime(CLOCK_MONOTONIC, &b); while ((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000 < ms); (void)end; }
static int tell[2];
static void *named(void *a) { prctl(PR_SET_NAME, "second"); *(int *)a = syscall(SYS_gettid); write(tell[1], "x", 1); pause(); return 0; }
static void nothing(int s) {}

int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    char path[128], b[4096]; struct stat st; int status;
    mkdir("/proc", 0755), say("mount", mount("proc", "/proc", "proc", 0, 0));
    struct statfs fs; statfs("/proc", &fs), printf("kind %lx\n", (long)fs.f_type);
    if (argc == 1) { setenv("COLOR", "red", 1); char *a[] = {argv[0], "two words", "", "end", 0}, *e[] = {"COLOR=red", "EMPTY=", 0}; execve(argv[0], a, e); }

    links("/proc/self"), links("/proc/self/exe"), links("/proc/self/cwd"), links("/proc/self/root"), links("/proc/mounts");
    show("/proc/self/cmdline"), show("/proc/self/environ"), show("/proc/self/comm"), show("/proc/1/comm");
    show("/proc/self/oom_score_adj"), show("/proc/self/setgroups"), show("/proc/sys/kernel/ostype"), show("/proc/sys/kernel/pid_max");
    show("/proc/swaps"), show("/proc/self/uid_map");
    say("nothing", open("/proc/nothing", O_RDONLY)), say("nobody", open("/proc/31999/stat", O_RDONLY)), say("not a number", open("/proc/01", O_RDONLY)), say("make", open("/proc/new", O_CREAT | O_RDWR, 0600));
    say("make a folder", mkdir("/proc/dir", 0700)), say("remove", unlink("/proc/meminfo")), say("read a folder", read(open("/proc/self", O_RDONLY), b, 9));
    printf("listed: %d %d %d %d %d\n", has("/proc", "1"), has("/proc", "self"), has("/proc", "meminfo"), has("/proc/self", "fd"), has("/proc", "nothing"));
    printf("tasks: %d, no more\n", has("/proc/self/task", "1"));
    lstat("/proc/self", &st), printf("self: mode %o\n", st.st_mode), stat("/proc/1", &st), printf("1: mode %o, owner %d\n", st.st_mode, st.st_uid), stat("/proc/meminfo", &st), printf("meminfo: mode %o, size %ld\n", st.st_mode, (long)st.st_size);
    stat("/proc/self/status", &st); struct stat st2; stat("/proc/1/status", &st2), printf("same file by two ways: %d\n", st.st_ino == st2.st_ino);

    // Descriptors.
    int f = open("/file", O_RDWR | O_CREAT | O_TRUNC, 0644), p[2]; write(f, "0123456789", 10), pipe(p);
    sprintf(path, "/proc/self/fd/%d", f), links(path);
    lstat(path, &st), printf("mode %o\n", st.st_mode), stat(path, &st), printf("of the file: %o %ld\n", st.st_mode, (long)st.st_size);
    int again = open(path, O_RDONLY); show(path), printf("own place: %ld %ld\n", (long)lseek(again, 0, SEEK_CUR), (long)lseek(f, 0, SEEK_CUR));
    unlink("/file"), links(path), say("still opens", open(path, O_RDWR) > 0), show(path);
    sprintf(path, "/proc/self/fd/%d", p[0]), links(path);
    int reader = open(path, O_RDONLY | O_NONBLOCK); write(p[1], "through", 7), memset(b, 0, 9), read(reader, b, 9), puts(b);
    sprintf(path, "/proc/self/fd/%d", p[1]); int writer = open(path, O_WRONLY); close(p[1]), say("one writer is left", read(reader, b, 9)), close(writer), say("none is", read(reader, b, 9));
    links("/proc/self/fd/99"), say("closed", open("/proc/self/fd/99", O_RDONLY));
    int ev = eventfd(0, 0); sprintf(path, "/proc/self/fd/%d", ev), links(path);
    sprintf(path, "/proc/self/fdinfo/%d", again), slurp(path), puts(line("pos:")), puts(line("flags:"));
    int dir = open("/proc/self/fd", O_RDONLY | O_DIRECTORY); printf("the listing sees itself: %d\n", ({ sprintf(path, "%d", dir); has("/proc/self/fd", path); }));
    say("a file is no folder", open(({ sprintf(path, "/proc/self/fd/%d/x", again); path; }), O_RDONLY));
    mkdir("/here", 0755), mkdir("/here/a b", 0755), chdir("/here/a b"), links("/proc/self/cwd"), show("/proc/self/cwd/../../proc/self/comm"), chdir("/"), links("/proc/self/cwd");

    // Status and numbers.
    slurp("/proc/self/status");
    const char *keys[] = {"Name:", "State:", "Tgid:", "Pid:", "PPid:", "TracerPid:", "Uid:", "Gid:", "Threads:", "NoNewPrivs:", "ShdPnd:", 0};
    for (int i = 0; keys[i]; i++) puts(line(keys[i]));
    sigset_t set; sigemptyset(&set), sigaddset(&set, SIGUSR1), sigprocmask(SIG_BLOCK, &set, 0), signal(SIGUSR2, SIG_IGN), signal(SIGTERM, nothing), kill(1, SIGUSR1);
    slurp("/proc/self/status"), puts(line("SigBlk:")), puts(line("SigIgn:")), puts(line("SigCgt:")), puts(line("ShdPnd:")), puts(line("CapEff:"));
    printf("sizes: %d %d\n", atoi(line("VmSize:") + 7) > 100, atoi(line("VmRSS:") + 6) > 10);
    prctl(PR_SET_NAME, "odd ) (name"), slurp("/proc/self/stat");
    char *end = strrchr(text, ')'); int fields = 2, ppid, group, session; for (char *q = end; *q; q++) fields += *q == ' '; char state; sscanf(end + 2, "%c %d %d %d", &state, &ppid, &group, &session);
    printf("stat: %.*s %c %d, %d fields, ends the line %d\n", (int)(end - text + 1), text, state, ppid, fields, text[strlen(text) - 1] == '\n');
    f = open("/proc/self/comm", O_RDWR), say("rename", write(f, "written\n", 8)), show("/proc/self/comm"), prctl(PR_GET_NAME, b), puts(b);
    f = open("/proc/self/oom_score_adj", O_RDWR | O_TRUNC), say("adjust", write(f, "-500\n", 5)), show("/proc/self/oom_score_adj"), say("too much", write(f, "2000", 4)), say("no number", write(f, "x", 1)), write(f, "0", 1);
    // Somebody without rights may only go up, and back to what somebody with them said last.
    write(f, "-200", 4), fflush(stdout); if (!fork()) { setuid(9); const char *v[] = {"500", "-200", "-201", "-1000", "0", "-199"}; for (int i = 0; i < 6; i++) printf("user 9, %s", v[i]), say("", write(f, v[i], strlen(v[i]))); if (!fork()) say("its child", write(f, "-300", 4)), fflush(stdout), _exit(0); wait(0), fflush(stdout), _exit(0); } wait(0), show("/proc/self/oom_score_adj"), write(f, "0", 1);
    long pages[7]; slurp("/proc/self/statm"), printf("statm: %d\n", sscanf(text, "%ld %ld %ld %ld %ld %ld %ld", pages, pages + 1, pages + 2, pages + 3, pages + 4, pages + 5, pages + 6));
    f = open("/proc/sys/kernel/hostname", O_WRONLY | O_TRUNC), say("host", write(f, "a-name\n", 7)), gethostname(b, 99), puts(b), show("/proc/sys/kernel/hostname");

    // Memory.
    char *m = mmap((void *)0x30000000, 3 * 4096, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); mprotect(m + 4096, 4096, PROT_READ | PROT_WRITE);
    f = open("/here/mapped file", O_RDWR | O_CREAT, 0600), ftruncate(f, 9000), mmap((void *)0x31000000, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, f, 4096);
    slurp("/proc/self/maps"); puts(line("30000000-30001000 r--p 00000000")), puts(line("30001000-")), puts(line("30002000-"));
    { char *l = line("31000000-"); printf("%.35s, %s at %ld\n", l, strchr(l, '/'), (long)(strchr(l, '/') - l)); }
    printf("stack %d\n", strstr(text, "[stack]\n") != 0);

    // Threads and children.
    pipe(tell); int tid = 0; pthread_t t; pthread_create(&t, 0, named, &tid), read(tell[0], b, 1), usleep(30000);
    sprintf(path, "/proc/self/task/%d/comm", tid), slurp(path), printf("thread: %s", text), show("/proc/self/comm");
    sprintf(path, "/proc/self/task/%d/stat", tid), slurp(path), printf("its state %c\n", *(strrchr(text, ')') + 2)), slurp("/proc/self/status"), puts(line("Threads:"));
    sprintf(b, "%d", tid), printf("listed %d, as a process %d\n", has("/proc/self/task", b), has("/proc", b));
    int pid = fork(); if (!pid) { prctl(PR_SET_NAME, "child"), write(tell[1], "x", 1), chdir("/here"), write(tell[1], "x", 1); pause(); _exit(0); }
    read(tell[0], b, 1), read(tell[0], b, 1), usleep(30000), sprintf(path, "/proc/%d", pid);
    int held = open(path, O_RDONLY | O_DIRECTORY), stat_held = openat(held, "stat", O_RDONLY);
    sprintf(b, "/proc/%d/comm", pid), slurp(b), printf("child: %s", text), sprintf(b, "/proc/%d/cwd", pid); { char c[99]; long n = readlink(b, c, 99); printf("its folder %.*s\n", (int)n, c); }
    sprintf(b, "/proc/%d/status", pid), slurp(b), puts(line("PPid:")), puts(line("State:"));
    kill(pid, SIGSTOP), waitpid(pid, 0, WUNTRACED), slurp(b), puts(line("State:")), kill(pid, SIGCONT);
    kill(pid, SIGKILL), usleep(50000), slurp(b), puts(line("State:")), sprintf(b, "/proc/%d/cmdline", pid), printf("no words: %ld\n", slurp(b)), sprintf(b, "/proc/%d/exe", pid); { char c[9]; say("nor a program", readlink(b, c, 9)); }
    waitpid(pid, 0, 0), say("gone", access(path, F_OK)), printf("through the folder: %d\n", openat(held, "stat", O_RDONLY) < 0), say("read what was open", read(stat_held, b, 9));
    fchdir(held); say("its folder is empty", open("stat", O_RDONLY)), chdir("/");

    // Another user looks.
    pid = fork(); if (!pid) { setgid(5), setuid(5); if (getuid() != 5) _exit(9); say("others may read", slurp("/proc/1/status") > 0), say("but not this", open("/proc/1/environ", O_RDONLY)), say("nor this", readlink("/proc/1/exe", b, 9)), say("nor list", open("/proc/1/fd", O_RDONLY)); _exit(0); }
    waitpid(pid, &status, 0); if (WEXITSTATUS(status) == 9) puts("no other user yet");

    // Figures.
    slurp("/proc/meminfo"); long total = atol(line("MemTotal:") + 9), mfree = atol(line("MemFree:") + 8), avail = atol(line("MemAvailable:") + 13); printf("memory: %d %d %d\n", total > 100000, mfree < total, avail > mfree / 2); { long most = atol(line("CommitLimit:") + 12), now = atol(line("Committed_AS:") + 13); void *big = mmap(0, 64 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); slurp("/proc/meminfo"); long then = atol(line("Committed_AS:") + 13); printf("promised: %d %d, more by what was asked for %d\n", most > 50000, now > 0, then - now > 60000 && then - now < 70000), munmap(big, 64 << 20); }
    slurp("/proc/cpuinfo"); int cpus = 0; for (char *q = text; (q = strstr(q, "processor\t: ")); q++) cpus++; printf("processors %d, %d, flags %d\n", cpus, (int)sysconf(_SC_NPROCESSORS_ONLN), strstr(line("flags"), " sse2 ") != 0);
    slurp("/proc/stat"), printf("stat: %d %d %d\n", !strncmp(text, "cpu  ", 5), strstr(text, "\ncpu1 ") != 0, atol(line("btime") + 6) > 1700000000);
    double up, idle, l1, l5, l15; int run, all, last; slurp("/proc/uptime"), printf("uptime: %d %d\n", sscanf(text, "%lf %lf", &up, &idle), up > 0), slurp("/proc/loadavg"), printf("load: %d\n", sscanf(text, "%lf %lf %lf %d/%d %d", &l1, &l5, &l15, &run, &all, &last));
    slurp("/proc/sys/kernel/random/uuid"), strcpy(b, text), printf("uuid: %zu %c %d\n", strlen(text), text[14], strchr("89ab", text[19]) != 0), slurp("/proc/sys/kernel/random/uuid"), printf("another: %d\n", strcmp(b, text) != 0);
    slurp("/proc/sys/kernel/random/boot_id"), strcpy(b, text), slurp("/proc/sys/kernel/random/boot_id"), printf("the same: %d\n", !strcmp(b, text));
    mkdir("/here/m", 0755), mount("t", "/here/a b", "tmpfs", MS_RDONLY, 0); slurp("/proc/self/mounts"); { char *q = strstr(text, "/here/a\\040b"); printf("mounted: %.*s\n", q ? (int)strcspn(q, ",") : 7, q ? q : "missing"); }
    slurp("/proc/self/mountinfo"); { char *q = strstr(text, " /here/a\\040b "); while (q > text && q[-1] != '\n') q--; int id, up2, ma, mi; char root[99], at[99], opt[99]; printf("mountinfo: %d ", sscanf(q, "%d %d %d:%d %98s %98s %98s", &id, &up2, &ma, &mi, root, at, opt)), printf("%s %s %.2s, a dash %d\n", root, at, opt, strstr(q, " - tmpfs ") != 0); }

    // Processor time.
    struct tms t0, t1; times(&t0), work(120), times(&t1); printf("used: %d\n", t1.tms_utime + t1.tms_stime - t0.tms_utime - t0.tms_stime >= 8);
    struct rusage u; getrusage(RUSAGE_SELF, &u), printf("usage: %d\n", u.ru_utime.tv_sec * 1000000 + u.ru_utime.tv_usec + u.ru_stime.tv_sec * 1000000 + u.ru_stime.tv_usec >= 80000);
    struct timespec c; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &c), printf("clock: %d\n", c.tv_sec * 1000 + c.tv_nsec / 1000000 >= 80);
    pid = fork(); if (!pid) { work(120), _exit(0); } wait4(pid, 0, 0, &u), printf("the child: %d\n", u.ru_utime.tv_sec * 1000000 + u.ru_utime.tv_usec + u.ru_stime.tv_sec * 1000000 + u.ru_stime.tv_usec >= 80000), times(&t1), printf("counted for the parent: %d\n", t1.tms_cutime + t1.tms_cstime >= 8);
    say("leave", umount2("/proc", MNT_DETACH));
    puts("done"), tcdrain(1);
    return 0;
}
