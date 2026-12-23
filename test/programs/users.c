// Users, groups and what they may do. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static void who(const char *what) { uid_t a, b, c; gid_t d, e, f; getresuid(&a, &b, &c), getresgid(&d, &e, &f); printf("%s: users %d %d %d, groups %d %d %d\n", what, a, b, c, d, e, f); }
static void copy(const char *from, const char *to, mode_t mode, int user, int group) { char b[65536]; int f = open(from, O_RDONLY), t = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0755); long n; while ((n = read(f, b, sizeof b)) > 0) write(t, b, n); fchown(t, user, group), fchmod(t, mode), close(f), close(t); }
#define AS(...) do { int s, p = fork(); if (!p) { __VA_ARGS__; _exit(0); } waitpid(p, &s, 0); if (s) printf("ended %x\n", s); } while (0)
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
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
    puts("done"), tcdrain(1);
    return 0;
}
