// binfmt_misc: files that are started through another program, by their first bytes or by the end of their name. Prints the
// same on Linux.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#define D "/proc/sys/fs/binfmt_misc"
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static long put(const char *p, const char *v, long n) { int f = open(p, O_WRONLY); if (f < 0) return printf("open: "), -1; long r = write(f, v, n < 0 ? strlen(v) : n); int e = errno; close(f), errno = e; return r; }
static void get(const char *p) { char b[2000]; int f = open(p, O_RDONLY); if (f < 0) { say(p, f); return; } long n = read(f, b, 1999); close(f), b[n < 0 ? 0 : n] = 0, printf("%s: %ld\n%s", p + (strncmp(p, D, sizeof D - 1) ? 0 : sizeof D - 1), n, b); }
static void make(const char *p, const char *v, long n, int mode) { unlink(p); int f = open(p, O_CREAT | O_WRONLY, 0700); write(f, v, n < 0 ? strlen(v) : n), fchmod(f, mode), close(f); }
static int order(const void *a, const void *b) { return strcmp(a, b); }
static void list(void) { char n[60][40]; int k = 0; DIR *d = opendir(D); struct dirent *e; while (d && (e = readdir(d)) && k < 60) if (e->d_name[0] != '.') strcpy(n[k++], e->d_name); if (d) closedir(d); qsort(n, k, 40, order); printf("there:"); for (int i = 0; i < k; i++) { char p[100]; struct stat s; sprintf(p, "%s/%s", D, n[i]), stat(p, &s), printf(" %s %o", n[i], s.st_mode & 0xffff); } puts(""); }
static void run(const char *what, const char *p, const char *first, int user) { int s; printf("%s -> ", what), fflush(stdout); int k = fork(); if (!k) { if (user) setuid(user); execl(p, first, "one", "two", (char *)0), printf("%s\n", strerror(errno)), fflush(stdout), _exit(0); } waitpid(k, &s, 0); if (s) printf("ended %x\n", s); }
#define ADD(what, rule) say(what, put(D "/register", rule, sizeof rule - 1))
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    if (argc && strstr(argv[0], "nterp")) { char l[100] = ""; long fd = getauxval(AT_EXECFD); int n = 0; for (int i = 0; i < argc; i++) printf("[%s] ", argv[i]); readlink("/proc/self/exe", l, 99); printf("by %s, told %s, flags %ld", l, (char *)getauxval(AT_EXECFN), getauxval(8)); if (fd) { char b[5] = ""; n = pread(fd, b, 4, 0), printf(", a file with %d bytes %02x%02x, may write %d", n, b[0] & 255, b[1] & 255, fcntl(fd, F_GETFL) & 3); } printf(", user %d\n", geteuid()); return 0; }
    mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0); int m = open("/modules/binfmt_misc.ko", O_RDONLY); if (m >= 0) syscall(313, m, "", 0), close(m);
    struct stat s; struct statfs f; say("the place for it", stat(D, &s)), printf("%o\n", s.st_mode), list(), say("mount", mount("binfmt_misc", D, "binfmt_misc", 0, 0)), statfs(D, &f), printf("type %lx\n", (long)f.f_type), list(), get(D "/status"); { int r = open(D "/register", O_RDONLY); char c; say("read register", read(r, &c, 1)), close(r); }
    char *me = "/interp"; { char b[1 << 16]; int a = open("/proc/self/exe", O_RDONLY), t = open(me, O_CREAT | O_WRONLY, 0755), t2 = open("/interp2", O_CREAT | O_WRONLY, 0755); long n; while ((n = read(a, b, sizeof b)) > 0) write(t, b, n), write(t2, b, n); fchmod(t, 0755), fchmod(t2, 0755), close(a), close(t), close(t2); }
    make("/a.odd", "oddtext and more", -1, 0755), make("/b.odd", "nothing", -1, 0755), make("/plain", "xxABCDyy", -1, 0755), make("/mask", "Q\x5f\x7fz", -1, 0755), make("/short", "od", -1, 0755), make("/shut", "oddtext", -1, 0600), make("/hidden", "oddtext", -1, 0711), make("/zero", "\0\1\2\3", 4, 0755), chmod("/", 0755);
    run("before", "/a.odd", "first", 0);
    ADD("by its first bytes", ":odd:M::oddtext::/interp:"), run("then", "/a.odd", "first", 0), run("too short", "/short", "first", 0), run("no right", "/shut", "first", 0), run("no right, a user", "/shut", "first", 5), run("can't be read", "/hidden", "first", 5), get(D "/odd"), get(D "/status"), list();
    ADD("the same name", ":odd:M::zzz::/interp:"), ADD("further on", ":further:M:2:ABCD::/interp2:P"), run("keeps its first word", "/plain", "first", 0), get(D "/further");
    ADD("with a mask", ":mask:M::Q\\x50\\x70:\\xff\\xf0\\xf0:/interp:"), run("masked", "/mask", "first", 0), get(D "/mask"), ADD("zeros", ":zero:M::\\x00\\x01\\x02::/interp:"), run("zeros", "/zero", "first", 0), get(D "/zero");
    ADD("by its name", ":ext:E::odd::/interp2:"), run("the newest first", "/a.odd", "first", 0), run("by name", "/b.odd", "first", 0), get(D "/ext");
    ADD("an open file", ":open:M::nothing::/interp:O"), run("open", "/b.odd", "first", 0), get(D "/open"), say("away with it", put(D "/ext", "-1", 2)), run("open", "/b.odd", "first", 0), list();
    ADD("its rights", ":creds:M::suid::/interp:C"), make("/suid", "suid", -1, 04755), chown("/suid", 7, 7), chmod("/suid", 04755), run("with its rights", "/suid", "first", 5), get(D "/creds"), ADD("kept open", ":fixed:M::fix::/interp2:F"), make("/fix", "fix", -1, 0755), get(D "/fixed"), rename("/interp2", "/gone"), run("without its place", "/fix", "first", 0), rename("/gone", "/interp2");
    say("off", put(D "/odd", "0", 1)), get(D "/odd"), run("off", "/a.odd", "first", 0), say("on", put(D "/odd", "1\n", 2)), run("on", "/a.odd", "first", 0), say("nonsense", put(D "/odd", "7", 1)), say("long nonsense", put(D "/odd", "hello", 5)), say("nothing", put(D "/odd", "", 0));
    say("all off", put(D "/status", "0", 1)), get(D "/status"), run("all off", "/a.odd", "first", 0), say("all on", put(D "/status", "1", 1)), run("all on", "/a.odd", "first", 0);
    ADD("no end", ":x1:M::abc::/interp"), ADD("another sign", "|x2|M||abc||/interp|"), get(D "/x2"), ADD("a line end", ":x3:M::abc::/interp:\n"), ADD("no such type", ":x4:Z::abc::/interp:"), ADD("no name", "::M::abc::/interp:"), ADD("a path as name", ":a/b:M::abc::/interp:"), ADD("a dot", ":.:M::abc::/interp:"), ADD("two dots", ":..:M::abc::/interp:"), ADD("no magic", ":x5:M::::/interp:"), ADD("no interpreter", ":x6:M::abc:::"), ADD("a wrong place", ":x7:M:-1:abc::/interp:"), ADD("a place too far", ":x8:M:300:abc::/interp:"), ADD("nearly", ":x9:M:125:abc::/interp:"), ADD("just over", ":x10:M:126:abc::/interp:"), ADD("masks of two lengths", ":x11:M::abc:\\xff:/interp:"), ADD("no such flag", ":x12:M::abc::/interp:Z"), ADD("all flags", ":x13:M::abc::/interp:POCF"), get(D "/x13"), ADD("a relative one", ":x14:M::abc::interp:"), get(D "/x14"), ADD("a path as end", ":x15:E::a/b::/interp:"), ADD("no end of name", ":x16:E::::/interp:"), ADD("too little", ":x"), ADD("nothing", ""), ADD("a missing one, kept open", ":x17:M::abc::/nope:F"), ADD("a missing one", ":x18:M::miss::/nope:"); make("/miss", "miss", -1, 0755), run("missing", "/miss", "first", 0);
    { char l[3000]; memset(l, 'a', 3000), memcpy(l, ":long:M::", 9), memcpy(l + 2990, "::/interp:", 10), say("much too long", put(D "/register", l, 3000)), memcpy(l + 1890, "::/interp:", 10), say("long", put(D "/register", l, 1900)); }
    chmod("/interp", 0711), run("a program that can't be read", "/interp", "nterp", 5), chmod("/interp", 0755), make("/s1", "#!/interp first\n", -1, 0755), make("/s2", "#!/s1 second\n", -1, 0755), make("/s3", "#!/s2\n", -1, 0755), make("/s4", "#!/s3 fourth\n", -1, 0755), make("/s5", "#!/s4\n", -1, 0755), make("/s6", "#!/s5\n", -1, 0755), run("a script", "/s1", "x", 0), run("through a script", "/s2", "x", 0), run("five deep", "/s5", "x", 0), run("six deep", "/s6", "x", 0), run("a folder", "/proc", "x", 0), (mkfifo("/ff", 0777), run("a pipe", "/ff", "x", 0));
    ADD("one that needs itself", ":loop:M::loop::/loop:"), make("/loop", "loop", -1, 0755), run("round and round", "/loop", "first", 0), make("/script", "#!/a.odd arg\n", -1, 0755), run("a script for one", "/script", "first", 0), ADD("before others", ":script:M::#!::/interp:"), run("scripts, too", "/script", "first", 0), say("away", put(D "/script", "-1", 2)), ADD("programs, too", ":elf:M::\\x7fELF::/a.odd:"), run("a program", "/interp", "first", 0), say("away", put(D "/elf", "-1", 2));
    say("all away", put(D "/status", "-1", 2)), list(), get(D "/status"), run("after", "/a.odd", "first", 0), say("make one", open(D "/new", O_CREAT | O_WRONLY, 0600)), say("take one away", unlink(D "/status")), ADD("again", ":odd:M::oddtext::/interp:"), say("take it away by name", unlink(D "/odd")), list(); int k = fork(); if (!k) { setuid(5), say("a user", put(D "/register", ":u:M::abc::/interp:", 19)), say("a user's status", put(D "/status", "0", 1)), fflush(stdout), _exit(0); } wait(0);
    say("umount", umount(D)), list(), run("still", "/a.odd", "first", 0), say("mount again", mount("b", D, "binfmt_misc", 0, 0)), list(), run("then", "/a.odd", "first", 0), say("a second place", (mkdir("/m2", 0755), mount("b", "/m2", "binfmt_misc", 0, 0))), say("seen there", access("/m2/odd", F_OK)); puts("done"), tcdrain(1); return 0;
}
