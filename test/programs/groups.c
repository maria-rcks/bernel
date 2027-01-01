// Control groups: making and removing them, who is in one, how it is told, its limits, and what is refused. Prints the
// same on Linux.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/vfs.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#define G "/sys/fs/cgroup"
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static char text[65536];
static char *get(const char *path) { int f = open(path, O_RDONLY); if (f < 0) { snprintf(text, 99, "(%s)", strerror(errno)); return text; } long n = 0, k; while ((k = read(f, text + n, sizeof text - 1 - n)) > 0) n += k; if (k < 0) snprintf(text, 99, "(%s)", strerror(errno)); else text[n] = 0; close(f); return text; }
static void show(const char *path) { printf("%s:\n%s", path + strlen(G), get(path)); if (*text == '(') puts(""); }
static long put(const char *path, const char *what) { int f = open(path, O_WRONLY); if (f < 0) return -1; long r = write(f, what, strlen(what)); int e = errno; close(f); errno = e; return r < 0 ? -1 : 0; }
static void puts_in(const char *path, const char *what) { char b[200]; snprintf(b, 200, "%s > %s", what, path + strlen(G)); say(b, put(path, what)); }
// Only lines every version has.
static void lines(const char *path, const char *known) { char *t = get(path); printf("%s:\n", path + strlen(G)); for (char *l = strtok(t, "\n"); l; l = strtok(0, "\n")) { char k[50]; snprintf(k, 50, " %.*s ", (int)strcspn(l, " "), l); if (strstr(known, k)) puts(l); } }
static int count(const char *path) { int n = 0; for (char *p = get(path); *p; p++) n += *p == '\n'; return n; }
static long number(const char *path) { return atol(get(path)); }
static long after(const char *path, const char *key) { char *p = strstr(get(path), key); return p ? atol(p + strlen(key)) : -1; }
struct list { uint64_t flags, pidfd, child_tid, parent_tid, exit_signal, stack, stack_size, tls, set_tid, set_tid_size, cgroup; };
static long into(int fd) { struct list l = {.flags = 0x200000000ull, .exit_signal = SIGCHLD, .cgroup = fd}; return syscall(435, &l, 88); }
static void own(const char *what) { char *p = strstr(get("/proc/self/cgroup"), "0::"); printf("%s: %s", what, p ? p : "none\n"); fflush(stdout); }
static int end(long p) { int s = -1; waitpid(p, &s, 0); return WIFSIGNALED(s) ? 1000 + WTERMSIG(s) : WEXITSTATUS(s); }
static int by_name(const void *a, const void *b) { return strcmp(*(char **)a, *(char **)b); }
static void files(const char *path) { char *n[200]; int k = 0; DIR *d = opendir(path); struct dirent *e; if (!d) { say("opendir", -1); return; } while ((e = readdir(d))) if (*e->d_name != '.' && (!strncmp(e->d_name, "cgroup.", 7) || !strncmp(e->d_name, "pids.", 5) || !strncmp(e->d_name, "memory.", 7) || e->d_type == DT_DIR)) n[k++] = strdup(e->d_name); closedir(d); qsort(n, k, sizeof *n, by_name); const char *known = " cgroup.controllers cgroup.events cgroup.kill cgroup.procs cgroup.stat cgroup.subtree_control cgroup.threads cgroup.type memory.current memory.max memory.high memory.events memory.stat memory.peak pids.current pids.max pids.events pids.peak "; for (int i = 0; i < k; i++) { char t[100]; snprintf(t, 100, " %s ", n[i]); if (strstr(known, t) || !strchr(n[i], '.')) printf(" %s", n[i]); } puts(""); }
static void *rest(void *a) { pause(); return 0; }
static long sleeper(const char *in) { fflush(stdout); long p = fork(); if (!p) { if (in) put(in, "0");  pause(); _exit(0); } return p; }
static int wait_for(const char *path, const char *want) { for (int i = 0; i < 500; i++) { if (strstr(get(path), want)) return 1; usleep(10000); } return 0; }
static void heard(int ino, int wd, const char *what) { char b[4096]; long n; usleep(60000); printf("%s:", what); while ((n = read(ino, b, sizeof b)) > 0) for (char *p = b; p < b + n; p += sizeof(struct inotify_event) + ((struct inotify_event *)p)->len) printf(" %x%s", ((struct inotify_event *)p)->mask, ((struct inotify_event *)p)->wd == wd ? "" : " another"); puts(""); }
int main(void) {
    struct statfs fs; struct stat st; int s; long p, q; char b[100];
    mkdir("/sys", 0755), mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0);
    say("sysfs", mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NOEXEC | MS_NODEV, "")), statfs("/sys", &fs), printf("kind %lx\n", (long)fs.f_type);
    say("a folder for it", stat(G, &st)), say("cgroup2", mount("cgroup2", G, "cgroup2", MS_NOSUID | MS_NOEXEC | MS_NODEV, "nsdelegate,memory_recursiveprot")), statfs(G, &fs), printf("kind %lx\n", (long)fs.f_type);
    own("at first"), printf("the top has:"), files(G), get(G "/cgroup.controllers"), printf("memory %d, pids %d\n", !!strstr(text, "memory"), !!strstr(text, "pids"));
    // Making one.
    say("mkdir", mkdir(G "/a", 0755)), printf("a new one has:"), files(G "/a"), show(G "/a/cgroup.controllers"), show(G "/a/cgroup.procs"), show(G "/a/cgroup.events"), show(G "/a/cgroup.type");
    say("again", mkdir(G "/a", 0755)), say("a name of a file", mkdir(G "/a/cgroup.procs", 0755)), say("a file", open(G "/a/x", O_CREAT | O_WRONLY, 0644)), say("in a missing one", mkdir(G "/none/b", 0755)), say("a link", symlink("x", G "/a/l")), say("unlink a file", unlink(G "/a/cgroup.procs"));
    stat(G "/a", &st), printf("mode %o, links %d\n", st.st_mode, (int)st.st_nlink), stat(G "/a/cgroup.procs", &st), printf("mode %o, size %d\n", st.st_mode, (int)st.st_size), stat(G "/a/cgroup.events", &st), printf("mode %o\n", st.st_mode), stat(G "/a/cgroup.kill", &st), printf("mode %o\n", st.st_mode);
    // Handing down controllers.
    show(G "/cgroup.subtree_control"), puts_in(G "/cgroup.subtree_control", "+memory +pids"), show(G "/cgroup.subtree_control"), show(G "/a/cgroup.controllers"), printf("now it has:"), files(G "/a");
    puts_in(G "/cgroup.subtree_control", "+nonsense"), puts_in(G "/cgroup.subtree_control", "memory"), puts_in(G "/a/cgroup.subtree_control", "+rdma"), show(G "/a/memory.max"), show(G "/a/pids.max"), show(G "/a/pids.current"), show(G "/a/memory.high"), lines(G "/a/memory.events", " low high max oom oom_kill "), show(G "/a/pids.events");
    // Who is in it.
    p = sleeper(0), snprintf(b, 100, "%ld\n", p), say("move", put(G "/a/cgroup.procs", b)), printf("it is there %d, not above %d\n", atol(get(G "/a/cgroup.procs")) == p, !strstr(get(G "/cgroup.procs"), b)), show(G "/a/cgroup.events"), show(G "/a/pids.current"), snprintf(b, 100, "/proc/%ld/cgroup", p), printf("says %s", strstr(get(b), "0::"));
    say("rmdir with somebody", rmdir(G "/a")), puts_in(G "/a/cgroup.procs", "99999"), puts_in(G "/a/cgroup.procs", "x"), puts_in(G "/a/cgroup.procs", "-1"), puts_in(G "/a/cgroup.procs", ""), puts_in(G "/a/cgroup.kill", "0"), puts_in(G "/a/cgroup.kill", "x"), puts_in(G "/a/cgroup.events", "1"), show(G "/a/cgroup.kill");
    say("mkdir below", mkdir(G "/a/b", 0755)), say("rmdir above", rmdir(G "/a")), puts_in(G "/a/cgroup.subtree_control", "+memory"), puts_in(G "/a/cgroup.subtree_control", "+pids"), show(G "/a/cgroup.subtree_control");
    puts_in(G "/a/cgroup.kill", "1"), printf("ended %d\n", end(p)), show(G "/a/cgroup.events"), puts_in(G "/a/cgroup.subtree_control", "+memory"), puts_in(G "/cgroup.subtree_control", "-pids"), show(G "/a/b/cgroup.controllers");
    p = sleeper(0), snprintf(b, 100, "%ld", p), say("into one that hands down memory", put(G "/a/cgroup.procs", b)), say("into its child", put(G "/a/b/cgroup.procs", b)), show(G "/a/cgroup.events"), printf("above has %d of its own\n", count(G "/a/cgroup.procs")), show(G "/a/pids.current");
    // Told of a change.
    int f = open(G "/a/cgroup.events", O_RDONLY), e = epoll_create1(0); struct pollfd w = {f, POLLPRI}; struct epoll_event ev = {.events = EPOLLPRI}, got;
    usleep(50000), read(f, text, 99), printf("quiet %d\n", poll(&w, 1, 50)), epoll_ctl(e, EPOLL_CTL_ADD, f, &ev), printf("quiet %d\n", epoll_wait(e, &got, 1, 0)), kill(p, SIGKILL), end(p), printf("told %d", poll(&w, 1, 5000)), printf(" %x", w.revents), printf(", epoll %d", epoll_wait(e, &got, 1, 5000)), printf(" %x\n", got.events), usleep(50000), pread(f, text, 99, 0), printf("%.12s, then quiet %d\n", text, poll(&w, 1, 50)), close(f), close(e);
    // clone3 straight into one.
    int d = open(G "/a/b", O_RDONLY | O_DIRECTORY); fflush(stdout); p = into(d); if (!p) { own("born in"); _exit(7); } printf("ended %d\n", end(p)); close(d), d = open(G "/a/b", O_PATH), fflush(stdout), p = into(d); if (!p) _exit(8); say("by a path only", p < 0 ? p : end(p)), close(d);
    p = into(99); if (!p) _exit(0); say("no such file", p); d = open("/", O_RDONLY), p = into(d); if (!p) _exit(0); say("another folder", p), close(d), d = open(G "/a/b/cgroup.procs", O_RDONLY), p = into(d); if (!p) _exit(0); say("a file of it", p), close(d), d = open(G "/a", O_RDONLY), p = into(d); if (!p) _exit(0); say("one that hands down memory", p), close(d);
    // Children are born where their maker is, and all of them end at once.
    fflush(stdout), p = fork(); if (!p) { put(G "/a/b/cgroup.procs", "0"); for (int i = 0; i < 20; i++) if (!fork()) { if (i % 2) fork(); pause(); } pause(); } for (int i = 0; i < 500 && count(G "/a/b/cgroup.procs") < 31; i++) usleep(10000); printf("many %d, %ld\n", count(G "/a/b/cgroup.procs"), number(G "/a/pids.current")), puts_in(G "/a/cgroup.kill", "1"), printf("ended %d\n", end(p)), printf("empty %d\n", wait_for(G "/a/cgroup.events", "populated 0")); while (waitpid(-1, 0, 0) > 0);
    // No more than so many.
    puts_in(G "/a/b/pids.max", "5"), show(G "/a/b/pids.max"), puts_in(G "/a/b/pids.max", "x"), puts_in(G "/a/b/pids.max", "-1"), fflush(stdout), p = fork(); if (!p) { put(G "/a/b/cgroup.procs", "0"); int n = 0, why = 0; pthread_t t; for (int i = 0; i < 2; i++) n += pthread_create(&t, 0, rest, 0) == 0; for (int i = 0; i < 10; i++) { long c = fork(); if (!c) pause(); if (c > 0) n++; else why = errno; } printf("had room for %d, then %s\n", n, strerror(why)); fflush(stdout); put(G "/a/b/cgroup.kill", "1"); pause(); } s = end(p), printf("ended %d, refused %d\n", s, after(G "/a/b/pids.events", "max ") > 0); while (waitpid(-1, 0, 0) > 0); puts_in(G "/a/b/pids.max", "max"), puts_in(G "/a/pids.max", "2"), fflush(stdout), p = fork(); if (!p) { put(G "/a/b/cgroup.procs", "0"); long c = fork(); if (!c) pause(); say("the limit above holds, first", c > 0 ? 0 : -1), c = fork(); if (!c) pause(); say("second", c), fflush(stdout), put(G "/a/cgroup.kill", "1"), pause(); } end(p); while (waitpid(-1, 0, 0) > 0); puts_in(G "/a/pids.max", "max");
    // No more memory than so much.
    puts_in(G "/a/b/memory.max", "16M"), show(G "/a/b/memory.max"), puts_in(G "/a/b/memory.max", "20000000"), show(G "/a/b/memory.max"), puts_in(G "/a/b/memory.max", "x"), put(G "/a/b/memory.swap.max", "0"), fflush(stdout);
    p = fork(); if (!p) { put(G "/a/b/cgroup.procs", "0"); char *m = mmap(0, 8 << 20, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); memset(m, 1, 8 << 20); long now = number(G "/a/b/memory.current"); printf("8 MiB: %d\n", now > 7 << 20 && now < 13 << 20), now = number(G "/a/memory.current"), printf("above: %d\n", now > 7 << 20 && now < 13 << 20), fflush(stdout), m = mmap(0, 64 << 20, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); memset(m, 1, 64 << 20); _exit(3); } s = end(p), printf("too much: ended %d, killed %ld\n", s, after(G "/a/b/memory.events", "oom_kill ")), printf("given back %d\n", number(G "/a/b/memory.current") < 4 << 20);
    // The largest one goes, not who asks.
    puts_in(G "/a/b/memory.max", "40M"), fflush(stdout), p = fork(); if (!p) { put(G "/a/b/cgroup.procs", "0"); char *m = mmap(0, 28 << 20, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); memset(m, 1, 28 << 20); pause(); } for (int i = 0; i < 500 && number(G "/a/b/memory.current") < 28 << 20; i++) usleep(10000); fflush(stdout), q = fork(); if (!q) { put(G "/a/b/cgroup.procs", "0"); char *m = mmap(0, 20 << 20, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); memset(m, 1, 20 << 20); _exit(4); } end(q), printf("the large one %d\n", end(p));
    // Files in memory and what the kernel keeps for a program are paid for as well.
    mkdir("/tmp", 0777), mount("tmpfs", "/tmp", "tmpfs", 0, 0), fflush(stdout), p = fork(); if (!p) { put(G "/a/b/cgroup.procs", "0"); int f = open("/tmp/x", O_CREAT | O_RDWR, 0600); static char b[1 << 20]; long at = number(G "/a/b/memory.current"); for (int i = 0; i < 12; i++) write(f, b, sizeof b); long now = number(G "/a/b/memory.current") - at; printf("12 MiB in a file: %d", now > 11 << 20 && now < 14 << 20), printf(", said as such %d", after(G "/a/b/memory.stat", "file ") > 11 << 20 && after(G "/a/b/memory.stat", "shmem ") > 11 << 20), unlink("/tmp/x"), close(f), usleep(200000), now = number(G "/a/b/memory.current") - at, printf(", gone %d\n", now < 3 << 20);
        int pp[64][2]; at = number(G "/a/b/memory.current"); for (int i = 0; i < 64; i++) pipe(pp[i]), write(pp[i][1], b, 65536); now = number(G "/a/b/memory.current") - at; printf("4 MiB in pipes: %d\n", now > 3 << 20 && now < 7 << 20), fflush(stdout); f = open("/tmp/y", O_CREAT | O_RDWR, 0600); for (int i = 0; i < 80; i++) write(f, b, sizeof b); _exit(3); } s = end(p), printf("too much in a file: ended %d\n", s), printf("the file stays paid for %d\n", number(G "/a/b/memory.current") > 20 << 20), unlink("/tmp/y"), usleep(200000), printf("and is given back %d\n", number(G "/a/b/memory.current") < 6 << 20);
    puts_in(G "/a/b/memory.max", "max"), printf("time used %d\n", after(G "/a/b/cpu.stat", "usage_usec ") > 0);
    // Nobody is born past a kill, however fast they multiply.
    mkdir(G "/a/k", 0755), put(G "/a/k/pids.max", "150"); int away = 0; for (int k = 0; k < 40; k++) { fflush(stdout), p = fork(); if (!p) { put(G "/a/k/cgroup.procs", "0"); for (;;) if (!fork()) { fork(), fork(); usleep(300); _exit(0); } else while (waitpid(-1, 0, WNOHANG) > 0); } while (strstr(get(G "/a/k/cgroup.events"), "populated 0")); usleep(k * 97), put(G "/a/k/cgroup.kill", "1"), end(p); int i = 0; while (i < 300 && !strstr(get(G "/a/k/cgroup.events"), "populated 0")) usleep(1000), i++; if (i == 300) away++, put(G "/a/k/cgroup.kill", "1"), usleep(50000); while (waitpid(-1, 0, WNOHANG) > 0); } printf("got away: %d\n", away), say("rmdir", rmdir(G "/a/k"));
    // The processors, shared by weight and by quota.
    puts_in(G "/cgroup.subtree_control", "+cpu"), show(G "/cgroup.subtree_control"), puts_in(G "/a/cgroup.subtree_control", "+cpu"), show(G "/a/b/cpu.weight"), show(G "/a/b/cpu.max"), puts_in(G "/a/b/cpu.weight", "0"), puts_in(G "/a/b/cpu.weight", "10001"), puts_in(G "/a/b/cpu.weight", "x"), puts_in(G "/a/b/cpu.max", "x"), puts_in(G "/a/b/cpu.max", "5 100000"), puts_in(G "/a/b/cpu.max", "50000 2000000"), puts_in(G "/a/b/cpu.max", "50000 200000"), show(G "/a/b/cpu.max"), puts_in(G "/a/b/cpu.max", "max"), show(G "/a/b/cpu.max");
    mkdir(G "/a/c", 0755), put(G "/a/b/cpu.weight", "300"), put(G "/a/c/cpu.weight", "100"), fflush(stdout); for (int i = 0; i < 12; i++) if (!fork()) { put(i < 4 ? G "/a/b/cgroup.procs" : G "/a/c/cgroup.procs", "0"); for (;;); } usleep(300000); long b0 = after(G "/a/b/cpu.stat", "usage_usec "), c0 = after(G "/a/c/cpu.stat", "usage_usec "); usleep(2000000); long b1 = after(G "/a/b/cpu.stat", "usage_usec ") - b0, c1 = after(G "/a/c/cpu.stat", "usage_usec ") - c0; double share = (double)b1 / (c1 + 1); if (share > 2 && share < 4.5) puts("three times the weight, three times the time"); else printf("WRONG: weights 300 and 100 gave %.2f\n", share); put(G "/a/cgroup.kill", "1"); while (waitpid(-1, 0, 0) > 0);
    puts_in(G "/a/c/cpu.max", "20000 100000"), fflush(stdout); for (int i = 0; i < 3; i++) if (!fork()) { put(G "/a/c/cgroup.procs", "0"); for (;;); } usleep(300000), c0 = after(G "/a/c/cpu.stat", "usage_usec "), usleep(2000000), c1 = after(G "/a/c/cpu.stat", "usage_usec ") - c0; if (c1 > 300000 && c1 < 520000) puts("a fifth of a processor"); else printf("WRONG: a quota of a fifth gave %ld us in 2 s\n", c1); printf("had to rest %d\n", after(G "/a/c/cpu.stat", "nr_throttled ") > 5), put(G "/a/cgroup.kill", "1"); while (waitpid(-1, 0, 0) > 0); say("rmdir", rmdir(G "/a/c")), put(G "/a/cgroup.subtree_control", "-cpu"), put(G "/cgroup.subtree_control", "-cpu");
    // Removing them.
    say("the inner one in use by a controller", put(G "/a/cgroup.subtree_control", "-memory -pids")), printf("and now:"), files(G "/a/b"), f = open(G "/a/b/cgroup.procs", O_RDWR), d = open(G "/a/b", O_RDONLY), say("rmdir", rmdir(G "/a/b")), say("read an open file of it", pread(f, text, 9, 0)), say("write", write(f, "0", 1)), say("born there", (p = into(d)) ? p : (_exit(0), 0)), say("mkdir there", mkdirat(d, "c", 0755)), close(f), close(d);
    say("gone", stat(G "/a/b", &st)), say("the same name", mkdir(G "/a/b", 0755)), say("rmdir", rmdir(G "/a/b")), lines(G "/a/cgroup.stat", " nr_descendants "), say("rmdir", rmdir(G "/a")), say("the top", rmdir(G)), printf("the top has:"), files(G);
    // One whose last process hasn't been asked for yet can go, and the process says where it was.
    mkdir(G "/z", 0755), fflush(stdout), p = fork(); if (!p) { put(G "/z/cgroup.procs", "0"); _exit(0); } wait_for(G "/z/cgroup.events", "populated 0"), usleep(20000), waitid(P_PID, p, (siginfo_t *)&text, WEXITED | WNOWAIT), say("rmdir after a zombie", rmdir(G "/z")), snprintf(b, 100, "/proc/%ld/cgroup", p), printf("says %s", strstr(get(b), "0::")), end(p);
    // And by watching the file.
    mkdir(G "/w", 0755); int ino = inotify_init1(IN_NONBLOCK), wd = inotify_add_watch(ino, G "/w/cgroup.events", IN_MODIFY); heard(ino, wd, "nothing yet"), p = sleeper(G "/w/cgroup.procs"), wait_for(G "/w/cgroup.events", "populated 1"), heard(ino, wd, "somebody came"), kill(p, 9), end(p), heard(ino, wd, "and left"), say("rmdir", rmdir(G "/w")), heard(ino, wd, "it is gone"), close(ino);
    // Somebody else's, handed to a user.
    mkdir(G "/u", 0755), mkdir(G "/u/in", 0755), chown(G "/u", 1000, 1000), chown(G "/u/cgroup.procs", 1000, 1000), chown(G "/u/in/cgroup.procs", 1000, 1000), stat(G "/u/cgroup.procs", &st), printf("owner %d\n", st.st_uid), p = sleeper(G "/u/cgroup.procs"), q = sleeper(0), wait_for(G "/u/cgroup.events", "populated 1"), fflush(stdout); long r = fork(); if (!r) { put(G "/u/cgroup.procs", "0"), setgid(1000), setuid(1000), say("its mkdir", mkdir(G "/u/v", 0755)), snprintf(b, 100, "%ld", p), say("within", put(G "/u/in/cgroup.procs", b)), snprintf(b, 100, "%ld", q), say("from outside", put(G "/u/in/cgroup.procs", b)), say("the top", put(G "/cgroup.procs", "0")), say("limits", put(G "/u/pids.max", "3")), say("rmdir", rmdir(G "/u/v")), fflush(stdout), _exit(0); } end(r), kill(p, 9), kill(q, 9), end(p), end(q), wait_for(G "/u/cgroup.events", "populated 0"), say("rmdir", rmdir(G "/u/in")), say("rmdir", rmdir(G "/u"));
    // What a group that is gone had stays, and counts for the one above as what it is.
    mkdir(G "/k", 0755), put(G "/k/cgroup.subtree_control", "+memory"), mkdir(G "/k/c", 0755), fflush(stdout), p = fork();
    if (!p) { put(G "/k/c/cgroup.procs", "0"); static char mib[1 << 20]; int o = open("/tmp/stays", O_CREAT | O_WRONLY, 0644); for (int i = 0; i < 8; i++) write(o, mib, sizeof mib); _exit(0); } end(p), say("rmdir", rmdir(G "/k/c"));
    int right = 0; for (int i = 0; i < 300 && !right; i++) right = after(G "/k/memory.stat", "shmem ") >= 8 << 20 && after(G "/k/memory.stat", "anon ") < 1 << 20, usleep(10000); printf("a file of a group that is gone: %s\n", right ? "still a file" : "something else"); if (!right) printf("%s", get(G "/k/memory.stat"));
    unlink("/tmp/stays"); for (right = 0; right < 300 && after(G "/k/memory.stat", "shmem ") >= 1 << 20; right++) usleep(10000); printf("and away: %d\n", right < 300);
    // Page tables count, and go when the memory does.
    int go[2], back[2]; char c; pipe(go), pipe(back), mkdir(G "/k/t", 0755), fflush(stdout), p = fork();
    if (!p) { put(G "/k/t/cgroup.procs", "0"); static char *all[1000]; for (long i = 0; i < 1000; i++) all[i] = mmap((void *)(0x100000000000 + (i << 30)), 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), *all[i] = 1; write(back[1], "x", 1), read(go[0], &c, 1); for (int i = 0; i < 1000; i++) munmap(all[i], 4096); write(back[1], "x", 1), read(go[0], &c, 1), _exit(0); }
    read(back[0], &c, 1); for (right = 0; right < 300 && after(G "/k/t/memory.stat", "pagetables ") < 7 << 20; right++) usleep(10000); printf("tables for 1000 places: %d", right < 300); write(go[1], "x", 1), read(back[0], &c, 1); for (right = 0; right < 300 && after(G "/k/t/memory.stat", "pagetables ") > 1 << 20; right++) usleep(10000); printf(", and none left %d\n", right < 300), write(go[1], "x", 1), end(p), rmdir(G "/k/t"), rmdir(G "/k");
    // A group's limit files belong to whoever made it, not to whoever was given it.
    mkdir(G "/d", 0755), put(G "/d/cgroup.subtree_control", "+pids"), chown(G "/d", 1000, 1000), chown(G "/d/cgroup.procs", 1000, 1000), chown(G "/d/cgroup.subtree_control", 1000, 1000), stat(G "/d/pids.max", &st), printf("given group's pids.max owner %d\n", (int)st.st_uid), fflush(stdout), p = fork();
    if (!p) { setgid(1000), setuid(1000), say("1000 sets the given group's limit", put(G "/d/pids.max", "3")), say("1000 makes one below", mkdir(G "/d/n", 0755)), say("1000 sets its limit", put(G "/d/n/pids.max", "5")), stat(G "/d/n/pids.max", &st), printf("made group's pids.max owner %d\n", (int)st.st_uid), fflush(stdout), _exit(0); }
    end(p), chown(G "/d/n", 2000, 2000), fflush(stdout), p = fork();
    if (!p) { setgid(1000), setuid(1000), say("1000 sets it after the folder is given away", put(G "/d/n/pids.max", "7")), fflush(stdout), _exit(0); }
    end(p), say("rmdir n", rmdir(G "/d/n")), say("rmdir d", rmdir(G "/d"));
    mkdir("/two", 0755), say("two at once", mount("cgroup2", "/two", "cgroup2", 0, 0)), mkdir(G "/seen", 0755), say("seen there", stat("/two/seen", &st)), rmdir("/two/seen"), say("and gone", stat(G "/seen", &st)), umount("/two"), say("umount", umount(G)), puts("done"), tcdrain(1);
    return 0;
}
