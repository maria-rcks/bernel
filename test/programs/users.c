// Users, groups and what they may do. Prints the same on Linux.
#define _GNU_SOURCE
#include <dirent.h>
#include <sys/uio.h>
#include <sys/fsuid.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <net/if.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <stdint.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static void who(const char *what) { uid_t a, b, c; gid_t d, e, f; getresuid(&a, &b, &c), getresgid(&d, &e, &f); printf("%s: users %d %d %d, groups %d %d %d\n", what, a, b, c, d, e, f); }
static void copy(const char *from, const char *to, mode_t mode, int user, int group) { char b[65536]; int f = open(from, O_RDONLY), t = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0755); long n; while ((n = read(f, b, sizeof b)) > 0) write(t, b, n); fchown(t, user, group), fchmod(t, mode), close(f), close(t); }
#define AS(...) do { int s, p = fork(); if (!p) { __VA_ARGS__; _exit(0); } waitpid(p, &s, 0); if (s) printf("ended %x\n", s); } while (0)
// Who somebody logged in as, and the number of that session: /proc/PID/loginuid and sessionid.
static long number(const char *path) { char b[40] = ""; int f = open(path, O_RDONLY); if (f < 0) return -2; long n = read(f, b, 39); close(f); return n > 0 ? atoll(b) : -3; }
static long login(const char *path, const char *v, long n) { int f = open(path, O_WRONLY); if (f < 0) return printf("open: "), -1; long r = write(f, v, n); int e = errno; close(f), errno = e; return r; }
#define LOGIN "/proc/self/loginuid"
#define SESSION "/proc/self/sessionid"
static long sid(void) { return number(SESSION); }
static void shows(const char *what) { printf("%s: %ld, a session %d\n", what, number(LOGIN), sid() != 4294967295); }
static void *inherits(void *a) { char p[64]; sprintf(p, "/proc/self/task/%d/loginuid", (int)syscall(SYS_gettid)); printf("a new thread has its maker's %ld\n", number(p)); return 0; }
static void *logs_in(void *a) { char p[64]; int t = syscall(SYS_gettid); sprintf(p, "/proc/self/task/%d/loginuid", t); say("a thread writes its process's", login(LOGIN, "7", 1)), say("its own", login(p, "8", 1)), printf("its own is %ld, its process's %ld\n", number(p), number(LOGIN)); if (!fork()) shows("a thread's child"), fflush(stdout), _exit(0); wait(0); pthread_t q; pthread_create(&q, 0, inherits, 0), pthread_join(q, 0); if (a) execl("/proc/self/exe", "users", "login", (char *)0); return 0; }
static void logins(void) {
    mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0); struct stat st; stat(LOGIN, &st), printf("mode %o\n", st.st_mode), stat(SESSION, &st), printf("mode %o\n", st.st_mode); char b[64]; int f = open(LOGIN, O_RDONLY); say("as it is", read(f, b, 64)), printf("ends in %d\n", b[9]), lseek(f, 3, 0), say("a part", read(f, b, 4)), printf("%.4s\n", b), close(f), shows("at first");
    AS(say("root", login(LOGIN, "1000", 4)), shows("then"); long s = sid(), was = s; AS(shows("a child"), printf("the same session %d\n", sid() == was); execl("/proc/self/exe", "users", "login", (char *)0)); say("another", login(LOGIN, "1001", 4)), shows("then"), printf("the next session %ld\n", sid() - s), s = sid(), say("the same again", login(LOGIN, "1001", 4)), printf("the next session %ld\n", sid() - s), s = sid(), say("nobody", login(LOGIN, "4294967295", 10)), shows("then"), say("one more", login(LOGIN, "5", 1)), printf("the next session %ld\n", sid() - s));
    shows("not in the parent");
    static const char *odd[] = {"1000\n", " 1000", "1000 ", "0x3e8", "010", "+5", "-1", "-5", "4294967294", "4294967296", "99999999999999999999", "abc", "12a", "\n", "5\n\n", "5\n6", "0"}; for (int i = 0; i < 17; i++) AS(printf("%2d ", i), say("written", login(LOGIN, odd[i], strlen(odd[i]))), shows("   then"));
    AS(say("nothing", login(LOGIN, "", 0)), say("with a zero", login(LOGIN, "12\0", 3)), shows("then")); AS(char l[5000]; memset(l, '0', 5000), l[4999] = '7', say("long", login(LOGIN, l, 5000)), shows("then"), say("a page less one", login(LOGIN, l + 905, 4095)), say("a page", login(LOGIN, l + 904, 4096)), shows("then"), say("as long as it may be", login(LOGIN, l + 4990, 10)), say("and a little longer", login(LOGIN, l + 4980, 20)), shows("then"));
    AS(int f = open(LOGIN, O_RDWR); say("further on", pwrite(f, "5", 1, 1)), say("at the start", write(f, "61", 2)), say("goes on", write(f, "2", 1)), shows("then"); char b[9] = ""; say("read behind it", read(f, b, 9)); lseek(f, 0, 0), say("read from the start", read(f, b, 9)), printf("%s\n", b)); AS(say("to the session", login(SESSION, "5", 1))); AS(int f = open(LOGIN, O_WRONLY); say("from nowhere", write(f, (void *)8, 4)); say("cut", ftruncate(f, 0)));
    // Others.
    char its[64]; int k = fork(); if (!k) pause(), _exit(0); sprintf(its, "/proc/%d/loginuid", k); say("another's", login(its, "3", 1)), printf("still %ld\n", number(its)); AS(setuid(5), printf("a user reads another's %ld\n", number(its)), say("and writes", login(its, "3", 1))); kill(k, 9), waitpid(k, 0, 0); say("nobody's", login(its, "3", 1)); sprintf(its, "/proc/%d/loginuid", getppid());
    AS(setuid(5), say("a user", login(LOGIN, "5", 1)), shows("then"), say("changes", login(LOGIN, "6", 1)), say("the same", login(LOGIN, "5", 1)), say("leaves", login(LOGIN, "4294967295", 10)), shows("then")); AS(int f = open(LOGIN, O_WRONLY); setuid(5), say("opened as root", write(f, "9", 1)), shows("then")); AS(login(LOGIN, "11", 2), setuid(5), say("set by root before", login(LOGIN, "5", 1)), shows("then")); AS(int f = open(LOGIN, O_WRONLY); login(LOGIN, "11", 2), setuid(5), say("opened as root, and set", write(f, "9", 1)), shows("then")); AS(int f = open(LOGIN, O_WRONLY); if (!fork()) { say("through its parent's", write(f, "9", 1)), fflush(stdout), _exit(0); } wait(0), shows("then"));
    AS(setuid(5), say("a user leaves what isn't set", login(LOGIN, "4294967295", 10)), shows("then")); AS(seteuid(5), say("for a while", login(LOGIN, "5", 1)), say("again", login(LOGIN, "6", 1)), shows("then"));
    AS(pthread_t t; pthread_create(&t, 0, logs_in, 0), pthread_join(t, 0), shows("the process")); AS(pthread_t t; pthread_create(&t, 0, logs_in, (void *)1), pthread_join(t, 0)); AS(login(LOGIN, "21", 2); if (!vfork()) execl("/proc/self/exe", "users", "login", (char *)0), _exit(1); wait(0));
    // A program that was started as that user owns its files there. One that only became the user doesn't.
    AS(setuid(5); execl("/proc/self/exe", "users", "sets", (char *)0)); AS(login(LOGIN, "31", 2), setuid(5), execl("/proc/self/exe", "users", "sets", (char *)0)); AS(setgid(6), setuid(5), stat(LOGIN, &st), printf("became one, owner %d %d, may be dumped %d\n", st.st_uid, st.st_gid, prctl(PR_GET_DUMPABLE)), say("so again", prctl(PR_SET_DUMPABLE, 1, 0, 0, 0)), stat(LOGIN, &st), printf("owner %d %d\n", st.st_uid, st.st_gid), say("now", login(LOGIN, "5", 1)), say("not any more", prctl(PR_SET_DUMPABLE, 0, 0, 0, 0)), stat(LOGIN, &st), printf("owner %d %d\n", st.st_uid, st.st_gid), stat("/proc/self", &st), printf("the folder's %d %d\n", st.st_uid, st.st_gid), say("two", prctl(PR_SET_DUMPABLE, 2, 0, 0, 0)));
    AS(printf("root may be dumped %d", prctl(PR_GET_DUMPABLE)), setresuid(5, 0, 0), printf(", another real user %d", prctl(PR_GET_DUMPABLE)), setgroups(0, 0), printf(", no groups %d", prctl(PR_GET_DUMPABLE)), setresuid(0, 0, 0), printf(", the same %d", prctl(PR_GET_DUMPABLE)), setegid(3), printf(", another group %d\n", prctl(PR_GET_DUMPABLE))); AS(prctl(PR_SET_DUMPABLE, 0, 0, 0, 0); AS(printf("a child of such a one %d\n", prctl(PR_GET_DUMPABLE))); execl("/proc/self/exe", "users", "login", (char *)0)); AS(setuid(9), execl("/as-5", "users", "login", (char *)0));
    umount("/proc");
}
// The user and group that files are asked for, apart from the others: setfsuid and setfsgid.
static long fu(long u) { return syscall(SYS_setfsuid, u); }
static long fg(long g) { return syscall(SYS_setfsgid, g); }
static void ids(const char *what) { printf("%s: ", what); FILE *f = fopen("/proc/thread-self/status", "r"); char l[200]; while (f && fgets(l, 200, f)) if (!strncmp(l, "Uid:", 4) || !strncmp(l, "Gid:", 4)) l[strlen(l) - 1] = ' ', printf("%s", l); if (f) fclose(f); long u = fu(-1), g = fg(-1); printf("asks as %ld %ld\n", u, g); }
static void made(const char *p) { struct stat st; unlink(p); int f = open(p, O_CREAT | O_WRONLY, 0600); if (f < 0) { say("make", f); return; } fstat(f, &st), printf("made by %d %d\n", st.st_uid, st.st_gid), close(f); }
static void *beside(void *a) { ids("a new thread has its maker's"); fu(8), fg(8), ids("its own"), say("mine as 8", open("/files/five", O_RDONLY)); return 0; }
static void fsids(void) {
    mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0), mkdir("/theirs", 0755), chmod("/theirs", 0777); int f = open("/theirs/five", O_CREAT | O_WRONLY, 0600); fchown(f, 5, 5), fchmod(f, 0600), close(f), f = open("/theirs/root", O_CREAT | O_WRONLY, 0600), fchmod(f, 0600), close(f), f = open("/theirs/group", O_CREAT | O_WRONLY, 0640), fchown(f, 0, 6), fchmod(f, 0640), close(f); struct stat st;
    AS(ids("at first"); long was = fu(1000), now = fu(-1), then = fu(0); printf("%ld %ld %ld\n", was, now, then), was = fg(1000), now = fg(-1), then = fg(0), printf("%ld %ld %ld\n", was, now, then), ids("back again"));
    AS(fg(5), fu(5), ids("as 5"); who("the others"), say("its file", open("/theirs/five", O_RDWR) > 0), say("root's", open("/theirs/root", O_RDONLY)), made("/theirs/new"), say("give away", chown("/theirs/new", 6, 6)), say("to a group", chown("/theirs/new", -1, 5)), say("another's mode", chmod("/theirs/root", 0644)), say("a device", mknod("/theirs/dev", S_IFCHR | 0600, 0x103)), say("a pipe", mkfifo("/theirs/pipe", 0600)), say("access by the real user", access("/theirs/root", R_OK)), say("by the effective one", faccessat(AT_FDCWD, "/theirs/root", R_OK, AT_EACCESS)), say("still root to kill", kill(1, 0)), say("to set the name", sethostname("x", 1)), say("to mount", mount("t", "/theirs", "tmpfs", MS_REMOUNT, "size=1")), printf("may be dumped %d\n", prctl(PR_GET_DUMPABLE)); if (!fork()) ids("a child"), fflush(stdout), _exit(0); wait(0); execl("/proc/self/exe", "users", "asks", (char *)0));
    AS(fu(5); ids("only the user"), made("/theirs/new"), say("the group's", open("/theirs/group", O_RDONLY)), fg(6), say("with the group", open("/theirs/group", O_RDONLY) > 0), say("another effective one", seteuid(7)), ids("follows"), fu(0), ids("the real one"), say("root's file", open("/theirs/root", O_RDONLY) > 0), made("/theirs/new"), seteuid(0), ids("back"));
    AS(fu(5); say("the group", setregid(-1, 9)), ids("only the group follows"), say("the same user", setresuid(-1, 0, -1)), ids("then"), fu(5), say("nothing changes", setresuid(-1, -1, -1)), ids("then"));
    AS(setresgid(4, 5, 6), setresuid(1, 2, 3), ids("not root"); long was[8]; was[0] = fu(9), was[1] = fu(1), was[2] = fu(3), was[3] = fu(9), was[4] = fu(2), was[5] = fu(0), was[6] = fu(-1); for (int i = 0; i < 7; i++) printf("%ld ", was[i]); puts("the user"); was[0] = fg(9), was[1] = fg(4), was[2] = fg(6), was[3] = fg(9), was[4] = fg(5), was[5] = fg(0), was[6] = fg(-1); for (int i = 0; i < 7; i++) printf("%ld ", was[i]); puts("the group"));
    AS(setresuid(1, 2, 3), fu(3); setresuid(1, 1, 1), ids("gone with the others"), fu(3), ids("not again")); AS(fu(5), setuid(7), fu(5), ids("root no more"));
    AS(fu(5), say("setreuid that changes nothing", setreuid(-1, -1)), ids("then"), fu(5), say("setuid to the same", setuid(0)), ids("then"), fu(5), say("setresuid to the same", setresuid(0, 0, 0)), ids("then"), fg(5), say("setresgid to nothing new", setresgid(0, -1, 0)), ids("then"));
    // The real user counts for access, and a further group is as good as the first.
    AS(setresgid(7, 0, 0), setresuid(5, 0, 0); say("access as the real user, its own", access("/theirs/five", R_OK | W_OK)), say("root's", access("/theirs/root", R_OK)), say("the real group's", access("/theirs/group", R_OK)), say("by the effective one", faccessat(AT_FDCWD, "/theirs/root", R_OK, AT_EACCESS)), say("but it opens", open("/theirs/root", O_RDONLY) > 0)); mkdir("/theirs/shut", 0700); AS(setresuid(5, 0, 0); say("behind a folder that is root's", access("/theirs/shut/x", F_OK)), say("and by the effective one", faccessat(AT_FDCWD, "/theirs/shut/x", F_OK, AT_EACCESS)));
    AS(gid_t g[] = {6, 9}; setgroups(2, g), setgid(5), setuid(5), made("/theirs/mine"), say("to a further group", chown("/theirs/mine", -1, 9)), say("to a stranger's", chown("/theirs/mine", -1, 10)), say("to itself", chown("/theirs/mine", 5, -1)), say("set-group, in the group", chmod("/theirs/mine", 02755)), stat("/theirs/mine", &st), printf("%o %d\n", st.st_mode, st.st_gid)); chown("/theirs/mine", 5, 10); AS(setgid(5), setuid(5), say("set-group, not in it", chmod("/theirs/mine", 02755)), stat("/theirs/mine", &st), printf("%o\n", st.st_mode)); AS(say("and by root", chmod("/theirs/mine", 02755)), stat("/theirs/mine", &st), printf("%o\n", st.st_mode));
    AS(fg(5), fu(5); pthread_t t; pthread_create(&t, 0, beside, 0), pthread_join(t, 0), ids("the thread that made it"), say("its file", open("/theirs/five", O_RDONLY) > 0)); AS(printf("dumped %d", prctl(PR_GET_DUMPABLE)), fu(0), printf(" %d", prctl(PR_GET_DUMPABLE)), fg(3), printf(" %d\n", prctl(PR_GET_DUMPABLE)));
    AS(say("strange", fu(0x7fffffff)), ids("then"), printf("%ld\n", fu(0xfffffffe)), printf("%ld\n", fu(-1)), say("rubbish above", fu(0x100000005)), printf("%ld\n", fu(-1))); umount("/proc");
}
// ---- times: each way to set them, on files of several kinds of owner, by who asks. One number each: 0, or the error
static void stamps(const char *who) {
    static const struct { const char *what; struct timespec t[2]; } how[] = {{"explicit", {{1000, 0}, {2000, 0}}}, {"both now", {{0, UTIME_NOW}, {0, UTIME_NOW}}}, {"now and omit", {{0, UTIME_NOW}, {0, UTIME_OMIT}}}, {"omit and now", {{0, UTIME_OMIT}, {0, UTIME_NOW}}}, {"omit and explicit", {{0, UTIME_OMIT}, {2000, 0}}}, {"now and explicit", {{0, UTIME_NOW}, {2000, 0}}}, {"both omit", {{0, UTIME_OMIT}, {0, UTIME_OMIT}}}};
    static const char *file[] = {"own", "shut", "read", "write", "group", "link", "ownlink", "none"}; printf("%s, on %s", who, "own shut read write group link ownlink none\n");
    #define ALL(name, call) do { printf("  %s:", name); for (int i = 0; i < 8; i++) { const char *p = file[i]; errno = 0; long r = call; printf(" %d", r ? errno : 0); } puts(""); } while (0)
    #define OPENED(call) ({ int f = open(p, O_RDONLY); if (f < 0) f = open(p, O_WRONLY); long r = -1; if (f >= 0) { r = call; int e = errno; close(f), errno = e; } r; })
    ALL("utimensat, no times", syscall(SYS_utimensat, AT_FDCWD, p, 0, 0)); ALL("the link itself", syscall(SYS_utimensat, AT_FDCWD, p, 0, AT_SYMLINK_NOFOLLOW)); ALL("descriptor, no times", OPENED(syscall(SYS_utimensat, f, 0, 0, 0)));
    for (int k = 0; k < 7; k++) { printf(" %s\n", how[k].what); ALL("path", syscall(SYS_utimensat, AT_FDCWD, p, how[k].t, 0)); ALL("the link itself", syscall(SYS_utimensat, AT_FDCWD, p, how[k].t, AT_SYMLINK_NOFOLLOW)); ALL("descriptor", OPENED(syscall(SYS_utimensat, f, 0, how[k].t, 0))); ALL("descriptor, empty path", OPENED(syscall(SYS_utimensat, f, "", how[k].t, AT_EMPTY_PATH))); }
    struct timeval v[2] = {{5, 6}, {7, 8}}; long u[2] = {5, 6};
    ALL("utimes", syscall(SYS_utimes, p, v)); ALL("utimes, no times", syscall(SYS_utimes, p, 0)); ALL("utime", syscall(SYS_utime, p, u)); ALL("utime, no times", syscall(SYS_utime, p, 0)); ALL("futimesat", syscall(SYS_futimesat, AT_FDCWD, p, v)); ALL("futimesat, no times", syscall(SYS_futimesat, AT_FDCWD, p, 0)); ALL("futimesat, descriptor", OPENED(syscall(SYS_futimesat, f, 0, v)));
}
static void put_times(const char *p, int mode, int user, int group) { close(open(p, O_CREAT | O_WRONLY, 0600)), chown(p, user, group), chmod(p, mode); }
static void times_of(void) {
    mkdir("/times", 0755), chdir("/times"), put_times("own", 0400, 5, 5), put_times("shut", 0600, 0, 0), put_times("read", 0644, 0, 0), put_times("write", 0666, 0, 0), put_times("group", 0660, 7, 6), symlink("write", "link"), symlink("read", "ownlink"), lchown("ownlink", 5, 5);
    stamps("root"); AS(setgroups(0, 0), setgid(5), setuid(5), stamps("the owner of some")); AS(gid_t g = 6; setgroups(1, &g), setgid(9), setuid(9), stamps("the owner of none, in the group")); AS(seteuid(5), stamps("root for a while as 5")); AS(setresuid(5, 0, 0), stamps("root with another real user"));
    struct stat s; struct timespec t[2] = {{1000, 5}, {2000, 6}}; AS(setuid(5), utimensat(AT_FDCWD, "own", t, 0)); stat("own", &s), printf("the owner's: %ld %ld\n", s.st_atim.tv_sec, s.st_mtim.tv_sec), stat("read", &s), t[0].tv_sec = s.st_mtim.tv_sec; AS(setuid(9), utimensat(AT_FDCWD, "read", t, 0)); stat("read", &s), printf("another's is as it was: %d\n", t[0].tv_sec == s.st_mtim.tv_sec), chdir("/");
}
// ---- who may look into whom: every pair of an asker and a process, and every way in. One number each, 0 or the error
#define ALL_RIGHTS_ (~0ul)
enum { CAP_CHOWN = 0, CAP_NET_RAW = 13, CAP_SYS_PTRACE = 19, CAP_SYS_ADMIN = 21, CAP_PERFMON = 38 };
static char rc_secret[16] = "secret";
static void rc_caps(unsigned long eff, unsigned long perm) { struct { unsigned v; int pid; } h = {0x20080522, 0}; struct { unsigned e, p, i; } d[2] = {{eff, perm, 0}, {eff >> 32, perm >> 32, 0}}; if (perm == ALL_RIGHTS_) { syscall(SYS_capget, &h, d); return; } if (syscall(SYS_capset, &h, d)) printf("capset %s\n", strerror(errno)); }
#define BIT(c) (1ul << (c))
static void rc_as(int u, int g, unsigned long eff, unsigned long perm) { setgroups(0, 0); if (perm && u) prctl(PR_SET_KEEPCAPS, 1); setresgid(g, g, g), setresuid(u, u, u), rc_caps(eff, perm); prctl(PR_SET_DUMPABLE, 1); }
static const char *rc_who[] = {"root", "root without rights", "root with one right", "root that may look", "5", "5 in group 6", "5 with one right", "5 with one right put down", "5 with another right", "root asking for files as 5", "5 effective only", "5 that may look", "6"};
static void rc_become(int k) { switch (k) { case 0: break; case 1: rc_as(0, 0, 0, 0); break; case 2: rc_as(0, 0, BIT(CAP_NET_RAW), BIT(CAP_NET_RAW)); break; case 3: rc_as(0, 0, BIT(CAP_SYS_PTRACE), BIT(CAP_SYS_PTRACE)); break; case 4: rc_as(5, 5, 0, 0); break; case 5: rc_as(5, 6, 0, 0); break;
    case 6: rc_as(5, 5, BIT(CAP_NET_RAW), BIT(CAP_NET_RAW)); break; case 7: rc_as(5, 5, 0, BIT(CAP_NET_RAW)); break; case 8: rc_as(5, 5, BIT(CAP_CHOWN), BIT(CAP_CHOWN)); break; case 9: rc_caps(ALL_RIGHTS_ & 0x1ffffffffff & ~(BIT(CAP_SYS_PTRACE) | BIT(CAP_SYS_ADMIN) | BIT(CAP_PERFMON)), 0x1ffffffffff & ~(BIT(CAP_SYS_PTRACE) | BIT(CAP_SYS_ADMIN) | BIT(CAP_PERFMON))); setfsgid(5), setfsuid(5); break; case 10: setegid(5), seteuid(5); break; case 11: rc_as(5, 5, BIT(CAP_SYS_PTRACE), BIT(CAP_SYS_PTRACE)); break; case 12: rc_as(6, 6, 0, 0); } }
static const char *rc_them[] = {"root", "root without rights", "root with one right", "5", "5 with one right", "5 that hides", "5 in group 6", "5 over root", "6"};
static void rc_them_be(int k) { switch (k) { case 1: rc_as(0, 0, 0, 0); break; case 2: rc_as(0, 0, BIT(CAP_NET_RAW), BIT(CAP_NET_RAW)); break; case 3: rc_as(5, 5, 0, 0); break; case 4: rc_as(5, 5, BIT(CAP_NET_RAW), BIT(CAP_NET_RAW)); break; case 5: rc_as(5, 5, 0, 0), prctl(PR_SET_DUMPABLE, 0); break; case 6: rc_as(5, 6, 0, 0); break; case 7: setresgid(5, 5, 0), setresuid(5, 5, 0), prctl(PR_SET_DUMPABLE, 1); break; case 8: rc_as(6, 6, 0, 0); } }
static int rc_E(long r) { return r < 0 ? errno : 0; }
static int rc_opens(int pid, const char *w, int flags) { char p[80]; sprintf(p, "/proc/%d/%s", pid, w); int f = open(p, flags), e = rc_E(f); if (f >= 0) { char b[9]; struct stat s; if (!fstat(f, &s) && S_ISREG(s.st_mode) && !strchr(w, '/')) { errno = 0; if (read(f, b, 8) < 0) e = 1000 + errno; } close(f); } return e; }
static int rc_reads(int pid, const char *w) { char p[80], b[99]; sprintf(p, "/proc/%d/%s", pid, w); return rc_E(readlink(p, b, 99)); }
static int rc_lists(int pid, const char *w) { char p[80]; sprintf(p, "/proc/%d/%s", pid, w); DIR *d = opendir(p); if (!d) return errno; int n = 0; while (readdir(d)) n++; closedir(d); return n > 2 ? 0 : 1000 + n; }
static int rc_stats(int pid, const char *w) { char p[80]; struct stat s; sprintf(p, "/proc/%d/%s", pid, w); return rc_E(stat(p, &s)); }
static void reaches(void) {
    mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0);
    // Linux can forbid even more, for whoever isn't a parent. That is another question.
    int y = open("/proc/sys/kernel/yama/ptrace_scope", O_WRONLY); if (y >= 0) write(y, "0", 1), close(y);
    mkdir("/r", 0755), close(open("/r/in", O_CREAT | O_RDWR, 0666)), chmod("/r/in", 0666); enum { T = sizeof rc_them / sizeof *rc_them, W = sizeof rc_who / sizeof *rc_who }; int pid[T], up[2]; pipe(up);
    for (int k = 0; k < T; k++) if (!(pid[k] = fork())) { int f = open("/r/in", O_RDWR); dup2(f, 7), chdir("/r"); strcpy(rc_secret, "mine"); rc_them_be(k); write(up[1], "x", 1); pause(); _exit(0); } for (int k = 0; k < T; k++) { char c; read(up[0], &c, 1); }
    puts("links read: root cwd exe fd/7 | followed: root/r/in cwd/in exe fd/7 | stat root fd/7 | listed fd fdinfo | opened fdinfo/7 maps environ | thread's root maps | memory read written");
    for (int w = 0; w < W; w++) { printf("%s\n", rc_who[w]); fflush(stdout); if (!fork()) { rc_become(w); for (int k = 0; k < T; k++) { int p = pid[k]; char o[16] = "", n[16] = "mine"; struct iovec a = {o, 5}, b = {rc_secret, 5}, c = {n, 5}; char t[30]; sprintf(t, "task/%d/root", p); char u[30]; sprintf(u, "task/%d/maps", p);
            printf("  %s:", rc_them[k]); printf(" %d %d %d %d |", rc_reads(p, "root"), rc_reads(p, "cwd"), rc_reads(p, "exe"), rc_reads(p, "fd/7")); printf(" %d %d %d %d |", rc_opens(p, "root/r/in", O_RDONLY), rc_opens(p, "cwd/in", O_RDONLY), rc_opens(p, "exe", O_RDONLY), rc_opens(p, "fd/7", O_RDONLY)); printf(" %d %d |", rc_stats(p, "root"), rc_stats(p, "fd/7")); printf(" %d %d |", rc_lists(p, "fd"), rc_lists(p, "fdinfo")); printf(" %d %d %d |", rc_opens(p, "fdinfo/7", O_RDONLY), rc_opens(p, "maps", O_RDONLY), rc_opens(p, "environ", O_RDONLY)); printf(" %d %d |", rc_reads(p, t), rc_opens(p, u, O_RDONLY));
            errno = 0; long r = process_vm_readv(p, &a, 1, &b, 1, 0); int e = rc_E(r); errno = 0; r = process_vm_writev(p, &c, 1, &b, 1, 0); printf(" %d %d\n", e, rc_E(r)); } fflush(stdout); _exit(0); } wait(0); }
    { int f = open("/r/in", O_RDWR); dup2(f, 7); AS(rc_as(5, 5, 0, 0), prctl(PR_SET_DUMPABLE, 0); printf("its own, hidden: %d %d %d %d %d\n", rc_reads(getpid(), "fd/7"), rc_opens(getpid(), "fd/7", O_RDONLY), rc_lists(getpid(), "fd"), rc_lists(getpid(), "fdinfo"), rc_opens(getpid(), "fdinfo/7", O_RDONLY)); printf("as self: %d\n", open("/proc/self/fd/7", O_RDONLY) < 0 ? errno : 0), fflush(stdout); char p[40]; sprintf(p, "/proc/self/task/%d/fd", getpid()); DIR *d = opendir(p); printf("its thread's: %d\n", d ? 0 : errno)); AS(setuid(5), printf("after another user: %d\n", open("/proc/self/fd/7", O_RDONLY) < 0 ? errno : 0)); close(7), close(f); }
    for (int k = 0; k < T; k++) kill(pid[k], 9); while (wait(0) > 0) {}
}
// ---- keys
static long key(int what, ...) { va_list v; va_start(v, what); long a[4]; for (int i = 0; i < 4; i++) a[i] = va_arg(v, long); va_end(v); return syscall(SYS_keyctl, what, a[0], a[1], a[2], a[3]); }
static long key_add(const char *t, const char *n, const void *d, long len, long ring) { return syscall(SYS_add_key, t, n, d, len, ring); }
static void key_is(const char *what, long k) { char b[300]; long r = key(6, k, (long)b, 300l, 0l); if (r < 0) say(what, r); else { char *s = b; printf("%s: %ld '%s'\n", what, r, s); } }
static void key_has(const char *what, long k) { char b[99] = {0}; long r = key(11, k, (long)b, 99l, 0l); if (r < 0) say(what, r); else printf("%s: %ld '%s'\n", what, r, b); }
static void key_ok(const char *what, long r) { say(what, r < 0 ? r : 0); }
static void *key_thread(void *a) { key_ok("a thread's ring", key(0, -1l, 1l, 0l, 0l)), key_is("is", -1), key_ok("in it", key_add("user", "t", "v", 1, -1)), key_ok("found", syscall(SYS_request_key, "user", "t", 0, 0)), key_ok("the process's", key_add("user", "p", "v", 1, -2)); return 0; }
static void keys(void) {
    long a, b, c, d; static char big[40000], z[8]; pthread_t t; int x;
    key_ok("no ring of its own", key(0, -1l, 0l, 0l, 0l)), key_ok("nor the process", key(0, -2l, 0l, 0l, 0l)), say("two rings of a user", key(0, -4l, 0l, 0l, 0l) != key(0, -5l, 0l, 0l, 0l)), key_is("user", -4), key_is("its sessions", -5), key_is("the session without its own", -3), key_ok("number 0", key(0, 0l, 0l, 0l, 0l)), key_ok("a group", key(0, -6l, 0l, 0l, 0l)), key_ok("asked for", key(0, -7l, 0l, 0l, 0l)), key_ok("below all", key(0, -9l, 0l, 0l, 0l)), key_ok("no such key", key(0, 77l, 0l, 0l, 0l));
    a = key(1, 0l, 0l, 0l, 0l), key_ok("a session", a), say("is it", key(0, -3l, 0l, 0l, 0l) == a), key_is("it", a), say("holds", key(11, a, (long)z, 8l, 0l)), say("an odd room", key(11, a, (long)z, 7l, 0l)), b = key(1, 0l, 0l, 0l, 0l), say("another", a != b && b > 0);
    a = key_add("user", "one", "secret", 6, -3), key_ok("add", a), key_is("one", a), key_has("one", a), say("the same again", key_add("user", "one", "other", 5, -3) == a), key_has("one", a), say("too little room", key(11, a, (long)big, 3l, 0l)), printf("untouched %d\n", big[0]), say("only how long", key(11, a, 0l, 0l, 0l)), say("a bad place", key(11, a, 8l, 99l, 0l)), say("described into little", key(6, a, (long)big, 5l, 0l)), printf("untouched %d\n", big[0]);
    say("no kind", key_add("", "n", "v", 1, -3)), say("unknown kind", key_add("what", "n", "v", 1, -3)), say("hidden kind", key_add(".what", "n", "v", 1, -3)), say("no name", key_add("user", "", "v", 1, -3)), say("nothing in it", key_add("user", "n", "", 0, -3)), say("too much", key_add("user", "n", big, 32768, -3)), key_ok("as much as goes", key_add("user", "n", big, 32767, -3)), say("a ring with data", key_add("keyring", "n", "v", 1, -3)), say("a hidden ring", key_add("keyring", ".n", 0, 0, -3)), say("a bad address", key_add("user", "n", (void *)8, 9, -3)), say("into a key", key_add("user", "m", "v", 1, a)), say("into nothing", key_add("user", "m", "v", 1, 55)), say("a login without whose", key_add("logon", "me", "v", 1, -3)), c = key_add("logon", "my:me", "v", 1, -3), key_ok("a login", c), key_is("login", c), key_has("login", c);
    b = key_add("keyring", "deep", 0, 0, -3), key_ok("a ring", b), key_is("ring", b), d = key_add("user", "two", "2", 1, b), key_ok("in it", d), say("found by name", key(10, -3l, (long)"user", (long)"two", 0l) == d), say("asked for", syscall(SYS_request_key, "user", "two", 0, 0) == d), say("not there", key(10, -3l, (long)"user", (long)"none", 0l)), say("not there", syscall(SYS_request_key, "user", "none", 0, 0)), say("of another kind", key(10, -3l, (long)"logon", (long)"two", 0l)), say("in a key", key(10, a, (long)"user", (long)"two", 0l)), say("numbers", key(11, b, (long)z, 8l, 0l)), printf("right %d\n", *(int *)z == d);
    say("link", key(8, d, -3l, 0l, 0l)), say("again", key(8, d, -3l, 0l, 0l)), say("unlink", key(9, d, b, 0l, 0l)), say("not in it", key(9, d, b, 0l, 0l)), key_has("still", d), say("in circles", key(8, b, b, 0l, 0l)), c = key_add("keyring", "inner", 0, 0, b), say("in circles", key(8, b, c, 0l, 0l)), say("into a key", key(8, d, a, 0l, 0l)), say("move", key(30, d, -3l, b, 0l)), say("moved", key(10, b, (long)"user", (long)"two", 0l) == d), say("move what isn't there", key(30, d, -3l, b, 0l)), say("strange move", key(30, d, b, -3l, 2l)), c = key_add("user", "two", "3", 1, -3), say("move over", key(30, d, b, -3l, 1l)), say("move over", key(30, d, b, -3l, 0l));
    say("update", key(2, d, (long)"new", 3l, 0l)), key_has("two", d), say("update a ring", key(2, b, (long)"new", 3l, 0l)), say("too much", key(2, d, (long)big, 5000l, 0l)), say("rights", key(5, d, 0x3f3f3f3fl, 0l, 0l)), key_is("two", d), say("strange rights", key(5, d, 0x40000000l, 0l, 0l)), say("owner", key(4, d, 7l, 8l, 0l)), key_is("two", d), say("nobody", key(4, d, -1l, -1l, 0l)), say("label", key(17, d, (long)big, 9l, 0l)), printf("'%s'\n", big), say("default place", key(14, 3l, 0l, 0l, 0l)), say("was", key(14, -1l, 0l, 0l, 0l)), say("no such place", key(14, 9l, 0l, 0l, 0l)), say("for the group", key(14, 6l, 0l, 0l, 0l)), say("fill in", key(12, d, (long)"x", 1l, 0l)), say("take over", key(16, 0l, 0l, 0l, 0l)), say("take over", key(16, d, 0l, 0l, 0l)), say("nothing known", key(99, 0l, 0l, 0l, 0l));
    say("a time", key(15, d, 1l, 0l, 0l)), key_has("two", d), usleep(1200000), key_has("over", d), key_is("over", d), say("asked for", syscall(SYS_request_key, "user", "two", 0, 0)), say("longer", key(15, d, 0l, 0l, 0l)), key_has("back", d), d = key_add("user", "three", "3", 1, -3), say("found by", key(10, -3l, (long)"user", (long)"two", 0l)), say("a time", key(15, d, 900l, 0l, 0l)), say("none", key(15, d, 0l, 0l, 0l)), key_has("three", d), say("revoke", key(3, d, 0l, 0l, 0l)), key_has("revoked", d), key_is("revoked", d), say("revoke again", key(3, d, 0l, 0l, 0l)), say("asked for", syscall(SYS_request_key, "user", "three", 0, 0)), say("found by", key(10, -3l, (long)"user", (long)"three", 0l)), key_ok("made again", c = key_add("user", "three", "4", 1, -3)), say("another", c != d), key_has("it", c), say("no longer valid", key(21, a, 0l, 0l, 0l)), usleep(300000), say("one", key(6, a, 0l, 0l, 0l)), say("clear a key", key(7, d, 0l, 0l, 0l)), say("clear", key(7, -3l, 0l, 0l, 0l)), say("empty", key(11, -3l, 0l, 0l, 0l));
    // Who has what: threads, a child, another program and another user.
    key_ok("the process's ring", key(0, -2l, 1l, 0l, 0l)), key_is("is", -2); pthread_create(&t, 0, key_thread, 0), pthread_join(t, 0), key_ok("not this thread's", key(0, -1l, 0l, 0l, 0l)), say("the thread's key", syscall(SYS_request_key, "user", "t", 0, 0)), key_ok("the process's key", syscall(SYS_request_key, "user", "p", 0, 0)), a = key_add("user", "kept", "v", 1, -3), fflush(stdout);
    if (!fork()) { say("the same session", syscall(SYS_request_key, "user", "kept", 0, 0) == a), key_ok("not the process's", key(0, -2l, 0l, 0l, 0l)), key_ok("another session", key(1, 0l, 0l, 0l, 0l)), say("not there", syscall(SYS_request_key, "user", "kept", 0, 0)), key_has("but root's", a), fflush(stdout), _exit(0); } wait(&x);
    key(5, a, 0x3f000000l, 0l, 0l); if (!fork()) { key(1, 0l, 0l, 0l, 0l), key_has("no rights", a), say("changed by root", key(5, a, 0x3f010000l, 0l, 0l)), fflush(stdout), _exit(0); } wait(&x); key(5, a, 0x3f010000l, 0l, 0l);
    b = key(1, (long)"shared", 0l, 0l, 0l), key_ok("a session with a name", b), key_is("it", b); if (!fork()) { key(1, 0l, 0l, 0l, 0l), say("joined by name", key(1, (long)"shared", 0l, 0l, 0l) == b), say("a hidden one", key(1, (long)".x", 0l, 0l, 0l)), fflush(stdout), _exit(0); } wait(&x); c = key_add("user", "open", "v", 1, -3), key(5, c, 0x3f010101l, 0l, 0l);
    if (!fork()) { setresgid(1000, 1000, 1000), setresuid(1000, 1000, 1000), key_has("a user in root's session", c), say("into it", key_add("user", "u", "v", 1, -3) > 0), key_ok("alone", key(1, 0l, 0l, 0l, 0l)), key_is("root's", c), key_has("root's", c), say("ended by a user", key(3, c, 0l, 0l, 0l)), key_is("its own", -4), key_is("its sessions", -5); a = key_add("user", "mine", "v", 1, -4), key_ok("mine", a), say("given away", key(4, a, 0l, -1l, 0l)), say("to its group", key(4, a, -1l, 1000l, 0l)); int n = 0; char w[20]; long r; while (n < 1000 && (sprintf(w, "k%d", n), r = key_add("user", w, "v", 1, -3)) > 0) n++; say("many", r), printf("enough %d\n", n > 150 && n < 200), key(7, -3l, 0l, 0l, 0l), usleep(300000), say("a lot", key_add("user", "big", big, 25000, -3)), fflush(stdout), _exit(0); } wait(&x);
}
// Single rights. First what each of them alone lets a user do, then how the sets change.
static int held; static char *page;
struct head { uint32_t version; int pid; }; struct third { uint32_t now, permitted, inheritable; };
#define VERSION_3 0x20080522
static int sets(unsigned long e, unsigned long p, unsigned long i) { struct head h = {VERSION_3, 0}; struct third d[2] = {{e, p, i}, {e >> 32, p >> 32, i >> 32}}; return syscall(SYS_capset, &h, d); }
static void have(const char *what) {
    struct head h = {VERSION_3, 0}; struct third d[2]; unsigned long b = 0, a = 0; syscall(SYS_capget, &h, d); for (int i = 0; i < 41; i++) b |= (unsigned long)(prctl(PR_CAPBSET_READ, i) == 1) << i, a |= (unsigned long)(prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_IS_SET, i, 0, 0) == 1) << i;
    printf("%s: now %lx, permitted %lx, inheritable %lx, bound %lx, ambient %lx, secure %x, user %d\n", what, d[0].now | (unsigned long)d[1].now << 32, d[0].permitted | (unsigned long)d[1].permitted << 32, d[0].inheritable | (unsigned long)d[1].inheritable << 32, b, a, prctl(PR_GET_SECUREBITS), geteuid());
}
static const char *deeds[] = {"give a file away", "read what is root's", "write what is root's", "look into a folder of root's", "change its mode", "kill root's", "set groups", "be somebody else", "a port below 1024", "a raw socket", "switch a link", "change the root", "read root's memory", "mount", "rename the machine", "run before others", "raise a limit", "set the clock", "make a device"};
static int deed(int k) {
    switch (k) {
    case 0: return chown("/r/mine", 5, -1); case 1: return open("/r/secret", O_RDONLY) < 0; case 2: return open("/r/secret", O_WRONLY) < 0; case 3: { struct stat t; return stat("/r/shut/in", &t); } case 4: return chmod("/r/secret", 0600); case 5: return kill(held, 0);
    case 6: { gid_t g = 5; return setgroups(1, &g); } case 7: return setresuid(5, 5, 5);
    case 8: { struct sockaddr_in a = {AF_INET, htons(80)}; int s = socket(AF_INET, SOCK_STREAM, 0); return bind(s, (void *)&a, sizeof a); } case 9: return socket(AF_INET, SOCK_RAW, IPPROTO_ICMP) < 0;
    case 10: { struct ifreq r = {0}; strcpy(r.ifr_name, "lo"), r.ifr_flags = IFF_UP; return ioctl(socket(AF_INET, SOCK_DGRAM, 0), SIOCSIFFLAGS, &r); } case 11: return chroot("/r");
    case 12: { char c; struct iovec a = {&c, 1}, b = {page, 1}; return syscall(SYS_process_vm_readv, held, &a, 1ul, &b, 1ul, 0ul) != 1; } case 13: return mount("x", "/r/on", "tmpfs", 0, 0); case 14: return sethostname("h", 1); case 15: return setpriority(PRIO_PROCESS, 0, -5);
    case 16: { struct rlimit l; getrlimit(RLIMIT_CORE, &l), l.rlim_cur = l.rlim_max = 0, setrlimit(RLIMIT_CORE, &l), l.rlim_max = 1; return setrlimit(RLIMIT_CORE, &l); } case 17: { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return clock_settime(CLOCK_REALTIME, &t); }
    default: return mknod("/r/all/device", S_IFCHR | 0600, 0x103) ? -1 : unlink("/r/all/device");
    }
}
static void rights(void) {
    mkdir("/r", 0755), mkdir("/r/shut", 0700), mkdir("/r/on", 0755), mkdir("/r/all", 0777), chmod("/r/all", 0777), close(open("/r/shut/in", O_CREAT, 0600)), close(open("/r/secret", O_CREAT, 0600)), chmod("/r/secret", 0600), close(open("/r/mine", O_CREAT, 0644)), chown("/r/mine", 1000, 1000); page = strdup("x");
    if (!(held = fork())) pause(), _exit(0);
    for (int k = 0; k < sizeof deeds / sizeof *deeds; k++) { printf("%s:", deeds[k]), fflush(stdout); for (int c = -1; c < 41; c++) { int p = fork(), s; if (!p) { unsigned long m = c < 0 ? 0 : 1ul << c; prctl(PR_SET_KEEPCAPS, 1), setgroups(0, 0), setresgid(1000, 1000, 1000), setresuid(1000, 1000, 1000), sets(m, m, 0); _exit(!!deed(k)); } waitpid(p, &s, 0); if (!s) printf(" %d", c); } puts(""); }
    kill(held, 9), waitpid(held, 0, 0); unsigned long all = (1ul << 41) - 1, some = 1ul << 1 | 1ul << 7 | 1ul << 8;
    have("root"); AS(setuid(5), have("a user")); AS(seteuid(5), have("for a while"), seteuid(0), have("and back")); AS(prctl(PR_SET_KEEPCAPS, 1), setuid(5), have("kept"), say("make them count", sets(some, all, 0)), have("then"), say("become root", setuid(0)), have("then"));
    AS(say("fewer", sets(some, some, 0)), have("then"), say("more again", sets(all, all, 0)), say("more than permitted", sets(all, some, 0)), say("to hand on", sets(some, some, some)), say("what is bound", sets(some, some, all)), have("then"), execl("/users", "users", "rights", (char *)0));
    AS(say("drop", prctl(PR_CAPBSET_DROP, 1, 0, 0, 0)), say("one there isn't", prctl(PR_CAPBSET_DROP, 41, 0, 0, 0)), say("hand it on", sets(all, all, 2)), have("still"), fflush(stdout), execl("/users", "users", "rights", (char *)0)); AS(sets(all & ~(1ul << 8), all, 0), say("drop without the right", prctl(PR_CAPBSET_DROP, 1, 0, 0, 0)));
    AS(say("ambient, not inheritable", prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, 10, 0, 0)), sets(all, all, 1ul << 10 | 1ul << 12), say("now", prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, 10, 0, 0)), say("one more", prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, 12, 0, 0)), say("back", prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_LOWER, 12, 0, 0)),
        prctl(PR_SET_KEEPCAPS, 1), setresuid(5, 5, 5), have("a user"), prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, 10, 0, 0), have("with it"), execl("/users", "users", "rights", (char *)0));
    AS(say("secure", prctl(PR_SET_SECUREBITS, 3, 0, 0, 0)), say("unlock", prctl(PR_SET_SECUREBITS, 1, 0, 0, 0)), say("off", prctl(PR_SET_SECUREBITS, 2, 0, 0, 0)), have("then"), execl("/users", "users", "rights", (char *)0)); AS(prctl(PR_SET_SECUREBITS, 4, 0, 0, 0), setuid(5), have("nothing follows"));
    AS(prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0), sets(some, some, 0), execl("/users", "users", "rights", (char *)0)); AS(prctl(PR_SET_KEEPCAPS, 1), have("asked to keep"), execl("/users", "users", "rights", (char *)0));
    struct head h = {VERSION_3, 1 + (getpid() == 1)}; struct third d[2] = {0}; say("another's", syscall(SYS_capset, &h, d)), h.version = 1, say("another version", syscall(SYS_capset, &h, d)), printf("%x\n", h.version);
}
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    if (argc > 1 && !strcmp(argv[1], "rights")) { have("after exec"), printf("secure %ld\n", getauxval(AT_SECURE)); return 0; }
    if (argc > 1 && !strcmp(argv[1], "asks")) { ids("after exec"); return 0; }
    if (argc > 1 && !strcmp(argv[1], "login")) { shows("after exec"), printf("may be dumped %d\n", prctl(PR_GET_DUMPABLE)); return 0; }
    if (argc > 1 && !strcmp(argv[1], "sets")) { struct stat st; stat(LOGIN, &st), printf("a user's program, owner %d %d, may be dumped %d\n", st.st_uid, st.st_gid, prctl(PR_GET_DUMPABLE)), shows("at first"), say("nothing", login(LOGIN, "4294967295", 10)), say("sets", login(LOGIN, "5", 1)), shows("then"), say("changes", login(LOGIN, "6", 1)), say("the same", login(LOGIN, "5", 1)), say("leaves", login(LOGIN, "4294967295", 10)), shows("then"); return 0; }
    if (argc > 1) { who(argv[1]), printf("secure %ld, told %ld %ld\n", getauxval(AT_SECURE), getauxval(AT_UID), getauxval(AT_EUID)); return 0; }
    who("at first"), say("groups", getgroups(0, 0));
    gid_t g[4] = {7, 8, 9}, got[4]; say("set groups", setgroups(3, g)), getgroups(4, got), printf("%d %d %d\n", got[0], got[1], got[2]), say("no room", getgroups(2, got));
    AS(say("group", setgid(5)), say("user", setuid(5)), who("all three"), say("back", setuid(0)), say("groups", setgroups(0, 0)), say("another", setgid(6)), printf("%d kept\n", getgroups(0, 0)));
    AS(setresuid(1, 2, 3), who("three users"), say("to the saved", setuid(3)), who("now"), say("to the real", setuid(1)), who("now"), say("to a stranger", setuid(4)), say("swap", setresuid(3, 1, 2)), say("swap within", setresuid(3, 1, 1)), who("now"));
    AS(setreuid(1, 2), who("two"), say("swap", setreuid(2, 1)), who("now"), say("stranger", setreuid(-1, 9)), setreuid(-1, 2), who("only the effective"));
    AS(seteuid(5), who("for a while"), say("back to root", seteuid(0)), who("root"));
    AS(setresgid(1, 2, 3), who("three groups"), setregid(4, 4), who("now"));
    AS(say("no such", setuid(-1)), say("keep all", setresuid(-1, -1, -1)), who("same"));
    // Files.
    chmod("/", 0755);
    close(open("/own", O_CREAT | O_WRONLY, 0600)), close(open("/group", O_CREAT | O_WRONLY, 0640)), chown("/group", 0, 8), close(open("/all", O_CREAT | O_WRONLY, 0644));
    chmod("/own", 0600), chmod("/group", 0640), chmod("/all", 0644), mkdir("/shut", 0700);
    AS(setuid(5); say("not mine", open("/own", O_RDONLY)), say("a further group's", open("/group", O_RDONLY) > 0), say("but only to read", open("/group", O_WRONLY)), say("everyone's", open("/all", O_RDONLY) > 0), say("not to write", open("/all", O_WRONLY)), say("a shut folder", chdir("/shut")), say("make at the top", mkdir("/mine", 0700)), say("give away", chown("/all", 5, 5)), say("change", chmod("/all", 0666)));
    AS(setgroups(0, 0), setuid(5); say("without the group", open("/group", O_RDONLY)));
    // Programs with their owner's rights.
    copy(argv[0], "/as-5", 04755, 5, 0), copy(argv[0], "/as-group", 02755, 0, 6), copy(argv[0], "/as-root", 04755, 0, 0), copy(argv[0], "/plain", 0755, 5, 5);
    AS(execl("/as-5", "as-5", "runs as 5", NULL));
    AS(setresuid(9, 9, 9), execl("/as-root", "x", "from 9 to root", NULL));
    AS(setresuid(9, 9, 9), execl("/as-group", "x", "with a group", NULL));
    AS(setresuid(9, 9, 9), execl("/plain", "x", "as before", NULL));
    AS(setresuid(9, 9, 9), prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0), execl("/as-root", "x", "gave that up", NULL));
    AS(setresuid(0, 9, 0), execl("/plain", "x", "the saved one follows", NULL));
    // Signals.
    int p = fork(); if (!p) { setuid(5), pause(), _exit(0); } usleep(20000);
    AS(setuid(6), say("a stranger", kill(p, 0)), say("root's", kill(1, SIGTERM)), say("nobody", kill(30000, 0)));
    AS(setuid(5), say("the same user", kill(p, 0)), say("first", kill(1, 0)), say("ends it", kill(p, SIGTERM)));
    int s; waitpid(p, &s, 0), printf("ended by %d\n", WTERMSIG(s));
    logins(), fsids(), times_of(), reaches(), keys(), rights(), puts("done"), tcdrain(1);
    return 0;
}
