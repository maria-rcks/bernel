// Users, groups and what they may do. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <stdint.h>
#include <termios.h>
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
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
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
    logins(), fsids(), puts("done"), tcdrain(1);
    return 0;
}
