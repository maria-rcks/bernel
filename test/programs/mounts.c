// Mounts the way init systems and containers use them, printed so that the output can be compared with Linux: a new root
// moved over the first one, chroot, pivot_root in both its usual forms, bind mounts, remounting and lazy unmounting.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/statfs.h>
#include <sys/sysinfo.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static void put(const char *p) { int f = open(p, O_CREAT | O_WRONLY, 0644); if (f < 0) say(p, -1); else (void)!write(f, p, strlen(p)), close(f); }
static void has(const char *p) { char b[90] = {0}; int f = open(p, O_RDONLY); if (f < 0) { say(p, -1); return; } (void)!read(f, b, 89); close(f); printf("%s holds '%s'\n", p, b); }
static void cwd(void) { char b[200]; long r = syscall(SYS_getcwd, b, 200); printf("cwd %s\n", r < 0 ? strerror(errno) : b); }
static long pivot(const char *a, const char *b) { return syscall(SYS_pivot_root, a, b); }
static long same(const char *a, const char *b) { struct stat x, y; if (stat(a, &x) || stat(b, &y)) return -1; return x.st_dev == y.st_dev && x.st_ino == y.st_ino; }
// Each tmpfs has limits of its own, which are exact.
static void room(const char *what) { struct statfs f; statfs("/t", &f), printf("%s: %ld pages, %ld free, %ld files, %ld free\n", what, (long)f.f_blocks, (long)f.f_bfree, (long)f.f_files, (long)f.f_ffree); }
static long fill(const char *p, long n) { static char b[4096]; long all = 0, r; int f = open(p, O_CREAT | O_WRONLY | O_APPEND, 0644); if (f < 0) return -1; while (all < n && (r = write(f, b, n - all < 4096 ? n - all : 4096)) > 0) all += r; close(f); return all; }
static void with(const char *o) { struct statfs f; int r = mount("t", "/t", "tmpfs", 0, o); statfs("/t", &f), printf("'%s': %s, %ld pages, %ld files\n", o, r ? strerror(errno) : "fine", r ? 0 : (long)f.f_blocks, r ? 0 : (long)f.f_files); if (!r) umount("/t"); }
static void again(const char *o) { int r = mount("t", "/t", 0, MS_REMOUNT, o); printf("again '%s': %s, ", o, r ? strerror(errno) : "fine"), room("now"); }
static void shown(const char *at) { char b[8192], w[99]; int f = open("/proc/mounts", O_RDONLY), n = 0, r; while ((r = read(f, b + n, 8191 - n)) > 0) n += r; b[n] = 0, close(f), sprintf(w, " %s tmpfs ", at); char *l = strstr(b, w); if (l) printf("shown:%.*s\n", (int)strcspn(l + strlen(w) - 1, "\n"), l + strlen(w) - 1); }
static void sizes(void) {
    mkdir("/t", 0755), mkdir("/u", 0755), mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0);
    struct sysinfo i; struct statfs f; sysinfo(&i); long all = i.totalram * i.mem_unit / 4096;
    mount("t", "/t", "tmpfs", 0, 0), statfs("/t", &f), printf("half of the memory %d, as many files %d\n", f.f_blocks == all / 2, f.f_files == all / 2), umount("/t");
    mount("t", "/t", "tmpfs", 0, "size=25%"), statfs("/t", &f), printf("a quarter %d\n", f.f_blocks == (all * 4096 * 25 / 100 + 4095) / 4096), umount("/t");
    const char *o[] = {"size=4097,nr_inodes=9", "size=1m,nr_inodes=1k", "size=2M,nr_inodes=0x10", "nr_blocks=7,nr_inodes=010", "size=0,nr_inodes=0", ",,size=8k,,nr_inodes=5,", "size=12x", "size=5%%", "size=1kk", "nr_inodes=-1", "mode=9", "uid=x", "size", "what=1", "what", "size=8k,what", "mode=0700,uid=5,gid=6,size=8k,nr_inodes=3", 0};
    for (int k = 0; o[k]; k++) with(o[k]);
    // two at once, one full
    mount("t", "/t", "tmpfs", 0, "size=64k,nr_inodes=6"), mount("u", "/u", "tmpfs", 0, "size=1m,mode=750,uid=3"), shown("/t"), shown("/u"), room("new");
    say("too much", fill("/t/a", 100000)), room("full"), say("one more", fill("/t/a", 1)), say("another", fill("/t/b", 1)), say("elsewhere", fill("/u/a", 100000)), say("over old", fill("/t/b", 0));
    say("longer", truncate("/t/a", 1 << 20)), room("a hole is free"), say("shorter", truncate("/t/a", 5000)), room("cut"), say("gone", unlink("/t/a")), room("empty");
    int g = open("/t/a", O_CREAT | O_RDWR, 0600); fill("/t/a", 20000), unlink("/t/a"), room("open without a name"), close(g), room("closed");
    // files: a second name counts as one
    say("name", link("/t/b", "/t/c")), say("folder", mkdir("/t/d", 0755)), say("short link", symlink("x", "/t/e")), room("some"); char l[200]; memset(l, 'l', 199), l[199] = 0;
    say("long link", symlink(l, "/t/f")), room("all files"), say("file", fill("/t/g", 1)), say("folder", mkdir("/t/g", 0755)), say("name", link("/t/b", "/t/g")), say("rename", rename("/t/b", "/t/d/b")), say("over it", rename("/t/f", "/t/e")), room("one less");
    say("name off", unlink("/t/c")), say("folder off", unlink("/t/d/b") | rmdir("/t/d")), say("link off", unlink("/t/e")), room("empty");
    // other limits while in use
    fill("/t/a", 40000), again("size=128k"), again("size=8k"), again("size=40k"), again("nr_inodes=1"), again("size=1m,nr_inodes=1"), again("nr_inodes=2"), again("what=1"), again("mode=700"), again("size=0"), again("size=1m"), say("more", fill("/t/a", 200000)), shown("/t"), umount("/t");
    // several programs at once get exactly what there is
    mount("t", "/t", "tmpfs", 0, "size=2000k,nr_inodes=20"); long sum = 0; int p[2], k; pipe(p); for (k = 0; k < 6; k++) if (!fork()) { char n[9]; sprintf(n, "/t/%d", k); long r = 0, x; for (int j = 0; j < 20; j++) { x = fill(n, 99999999); r = x > 0 ? r + x : r; if (j < 19 && k % 2) unlink(n), r = 0; } write(p[1], &r, 8), _exit(0); }
    for (k = 0; k < 6; k++) { long r; read(p[0], &r, 8), sum += r; } while (wait(0) > 0) {} sum += fill("/t/rest", 99999999), printf("together %ld\n", sum), room("full");
    // a mapped page without room
    int m = open("/t/m", O_CREAT | O_RDWR, 0644); ftruncate(m, 8192); if (!(k = fork())) { char *q = mmap(0, 8192, PROT_READ | PROT_WRITE, MAP_SHARED, m, 0); *q = 1, _exit(0); } int x; waitpid(k, &x, 0), printf("mapped: signal %d\n", WTERMSIG(x)), close(m), umount("/t"), umount("/u");
    mount("t", "/t", "ramfs", 0, "size=4k,what,mode=711"), say("ramfs", fill("/t/a", 50000)), umount("/t");
}
// What nosuid, nodev and noexec keep from happening, one at a time and after a remount. Everything in /t is open to everybody.
static void runs(const char *what, const char *p) { int k; fflush(stdout); if (!(k = fork())) { setgid(9), setuid(9), execl(p, "mounts", "who", (char *)0); printf("%s: not run, %s\n", what, strerror(errno)), fflush(stdout), _exit(0); } waitpid(k, 0, 0); }
static void try(const char *what) {
    struct statfs f; statfs("/t", &f), printf("-- %s, statfs says %lx\n", what, (long)f.f_flags & 0xf), shown("/t"), runs("a program", "/t/self"), runs("its owner's rights", "/t/root"), runs("a script", "/t/script"), say("may run it", access("/t/self", X_OK));
    int d = open("/t/null", O_RDWR), e = open("/t/self", O_RDONLY); say("a device", d < 0 ? -1 : 0), say("only its path", close(open("/t/null", O_PATH))), close(d); void *m = mmap(0, 4096, PROT_READ | PROT_EXEC, MAP_PRIVATE, e, 0); say("map it to run", m == MAP_FAILED ? -1 : 0); if (m != MAP_FAILED) munmap(m, 4096);
    m = mmap(0, 4096, PROT_READ, MAP_PRIVATE, e, 0), say("map it to read", m == MAP_FAILED ? -1 : 0), say("and then run", mprotect(m, 4096, PROT_READ | PROT_EXEC)), munmap(m, 4096), close(e);
}
static void kept(void) {
    static char b[65536]; mkdir("/v", 0755), say("mount for flags", mount("t", "/t", "tmpfs", 0, "mode=755")); const char *to[] = {"/t/self", "/t/root"};
    for (int k = 0; k < 2; k++) { int i = open("/proc/self/exe", O_RDONLY), o = open(to[k], O_CREAT | O_WRONLY, 0755), n; while ((n = read(i, b, sizeof b)) > 0) (void)!write(o, b, n); close(i), close(o); } chmod("/t/root", 04755);
    int o = open("/t/script", O_CREAT | O_WRONLY, 0755); dprintf(o, "#!/t/self who\n"), fchmod(o, 0755), close(o), mknod("/t/null", S_IFCHR | 0666, 0x103), chmod("/t/null", 0666);
    try("none"); for (int k = 0; k < 3; k++) mount(0, "/t", 0, MS_REMOUNT | MS_BIND | (k == 0 ? MS_NOSUID : k == 1 ? MS_NODEV : MS_NOEXEC), 0), try(k == 0 ? "nosuid" : k == 1 ? "nodev" : "noexec");
    // A bind takes them along, and can have others than the mount it came from. What was open before stays.
    int d = (mount(0, "/t", 0, MS_REMOUNT | MS_BIND, 0), open("/t/null", O_RDWR)); mount(0, "/t", 0, MS_REMOUNT | MS_BIND | MS_NOSUID | MS_NODEV, 0), say("through one from before", write(d, "x", 1)), close(d);
    say("bind", mount("/t", "/v", 0, MS_BIND, 0)), shown("/v"), runs("there", "/v/root"), mount(0, "/v", 0, MS_REMOUNT | MS_BIND, 0), runs("there, without", "/v/root"), runs("where it was", "/t/root"), say("off", umount("/v") | umount("/t"));
    say("new with all", mount("t", "/t", "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC | MS_RDONLY, 0)), shown("/t"), umount("/t");
}
// How often reading a file three times sets its time.
static void times(const char *what, const char *p) { int f = open(p, O_CREAT | O_RDWR, 0644), n = 0; struct stat a, b; char c; (void)!pwrite(f, "x", 1, 0); usleep(20000); for (int k = 0; k < 3; k++) fstat(f, &a), (void)!pread(f, &c, 1, 0), fstat(f, &b), n += a.st_atim.tv_sec != b.st_atim.tv_sec || a.st_atim.tv_nsec != b.st_atim.tv_nsec, usleep(20000); close(f), printf("%s: %d of 3 reads are noted\n", what, n); }
// `mount_setattr`: the same flags, for one mount or for all from there on, set and cleared.
struct attr { unsigned long set, clear, sharing, space, later; };
static long attr(const char *at, int flags, unsigned long set, unsigned long clear) { struct attr a = {set, clear}; return syscall(442, AT_FDCWD, at, flags, &a, 32l); }
static void both(const char *what) { printf("%s: ", what), shown("/t"), shown("/t/in"), shown("/t/in/deep"); }
static void attributes(void) {
    enum { ALL = 0x8000, RO = 1, SUID = 2, DEV = 4, EXEC = 8, NOATIME = 0x10, STRICT = 0x20, TIMES = 0x70 }; struct attr a = {RO}; mount("t", "/t", "tmpfs", 0, 0), mkdir("/t/in", 0755), mount("t", "/t/in", "tmpfs", MS_NOSUID, 0), mkdir("/t/in/deep", 0755), mount("t", "/t/in/deep", "tmpfs", 0, 0); both("at first");
    say("one", attr("/t", 0, SUID | DEV, 0)), both("then"), say("all", attr("/t", ALL, RO | EXEC, SUID)), both("then"), say("write", open("/t/in/new", O_CREAT | O_WRONLY, 0644)), say("one of them again", attr("/t/in", 0, 0, RO)), say("write", close(open("/t/in/new", O_CREAT | O_WRONLY, 0644))), both("then");
    say("clear all", attr("/t", ALL, 0, RO | SUID | DEV | EXEC)), both("then"); int f = open("/t/in/deep/file", O_CREAT | O_WRONLY, 0644); say("read-only while one writes", attr("/t", ALL, RO | EXEC, 0)), both("nothing changed"), say("remount it", mount(0, "/t/in/deep", 0, MS_REMOUNT | MS_BIND | MS_RDONLY, 0)), say("still writes", write(f, "x", 1)), close(f), say("and now", attr("/t", ALL, RO, 0)), both("then"), attr("/t", ALL, 0, RO);
    say("no times", attr("/t", 0, NOATIME, TIMES)), both("then"), say("strict", attr("/t/in", 0, STRICT, TIMES)), times("strict", "/t/in/new"), times("usual", "/t/in/deep/file"), times("none", "/t/file"), say("times without clearing", attr("/t", 0, NOATIME, 0)), say("a part of them", attr("/t", 0, 0, NOATIME)), say("two of them", attr("/t", 0, NOATIME | STRICT, TIMES)), say("unknown", attr("/t", 0, 1ul << 40, 0)), say("nothing", attr("/t", 0, 0, 0)), say("nothing nowhere", attr("/nowhere", 0, 0, 0));
    say("not a mount", attr("/t/in/new", 0, RO, 0)), say("not there", attr("/t/none", 0, RO, 0)), say("odd flags", attr("/t", 1, RO, 0)), say("too short", syscall(442, AT_FDCWD, "/t", 0, &a, 24l)), say("longer", syscall(442, AT_FDCWD, "/t", 0, &a, 40l)), a.later = 1, say("longer, and not zero", syscall(442, AT_FDCWD, "/t", 0, &a, 40l)), a.later = 0;
    say("nowhere to read", syscall(442, AT_FDCWD, "/t", 0, 8l, 32l)), a.sharing = MS_PRIVATE | MS_SLAVE, say("two ways to share", syscall(442, AT_FDCWD, "/t", 0, &a, 32l)), a.sharing = 1, say("no way to share", syscall(442, AT_FDCWD, "/t", 0, &a, 32l)), a.sharing = MS_PRIVATE, say("private", syscall(442, AT_FDCWD, "/t", ALL, &a, 32l));
    int d = open("/t", O_PATH); a.sharing = 0, a.set = EXEC, say("by descriptor", syscall(442, d, "", 0x1000, &a, 32l)), both("then"), close(d); fflush(stdout); if (!fork()) { setuid(9), say("a user", attr("/t", 0, SUID, 0)), fflush(stdout), _exit(0); } wait(0); umount("/t/in/deep"), umount("/t/in"), say("off", umount("/t"));
}
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    if (argc > 1 && !strcmp(argv[1], "who")) { printf("runs as %d, really %d\n", geteuid(), getuid()); return 0; }
    say("pivot_root on the first root", (mkdir("/n", 0755), mount("n", "/n", "tmpfs", 0, "mode=0751"), mkdir("/n/old", 0755), pivot("/n", "/n/old")));
    struct stat s; stat("/n", &s), printf("mode %o\n", s.st_mode);
    // what switch_root does
    put("/n/new"), put("/first"), chdir("/n"), say("move", mount(".", "/", 0, MS_MOVE, 0)), say("chroot", chroot(".")), cwd(), has("/new"), has("/first");
    say("up from the root", same("/..", "/")), say("chroot to a file", chroot("/new")), say("to nothing", chroot("/none"));
    int fd = open("/dev/null", O_RDONLY); say("no devices", fd);
    mkdir("/dev", 0755), say("devices", mount("dev", "/dev", "devtmpfs", 0, 0) && errno != EBUSY ? -1 : 0), say("there", access("/dev/null", F_OK));
    // pivot_root as its manual shows it
    mkdir("/a", 0755), say("mount a", mount("a", "/a", "tmpfs", 0, 0)), mkdir("/a/old", 0755), put("/a/file of a");
    mkdir("/plain", 0755), say("not a mount", pivot("/plain", "/plain")), say("old one outside", pivot("/a", "/plain")), say("the root itself", pivot("/", "/"));
    int kid = fork(); if (!kid) { pause(); } // another process with the same root
    say("pivot_root", pivot("/a", "/a/old")), cwd(), say("chdir", chdir("/")), cwd(), has("/file of a"), has("/old/new"), has("/new"), say("devices moved", access("/old/dev/null", F_OK));
    say("up", same("/..", "/")), say("old is busy or not", umount("/old") && errno == EBUSY), say("still there", access("/old/new", F_OK));
    say("lazily", umount2("/old", MNT_DETACH)), say("gone", access("/old/new", F_OK)), say("rmdir", rmdir("/old")), kill(kid, 9), waitpid(kid, 0, 0);
    // and with the old root under the new one, as container tools do
    mkdir("/b", 0755), say("mount b", mount("b", "/b", "tmpfs", 0, 0)), put("/b/file of b"), chdir("/b"), say("pivot .", pivot(".", ".")), say("detach .", umount2(".", MNT_DETACH)), say("chdir", chdir("/")), cwd(), has("/file of b"), has("/file of a");
    // binds
    mkdir("/x", 0755), mkdir("/y", 0755), mkdir("/x/in", 0755), put("/x/one"), put("/x/in/two");
    say("bind", mount("/x", "/y", 0, MS_BIND, 0)), has("/y/one"), say("same file", same("/x/one", "/y/one")), put("/y/three"), has("/x/three"), say("link across", link("/x/one", "/y/four")), say("rename across", rename("/x/one", "/y/five"));
    say("bind a part", (mkdir("/z", 0755), mount("/x/in", "/z", 0, MS_BIND, 0))), has("/z/two"), say("up from a part", same("/z/..", "/")), chdir("/z"), cwd();
    say("rmdir under a bind", rmdir("/x/in")), say("remove the point", (chdir("/"), rmdir("/z")));
    say("bind a file", mount("/x/one", "/y/three", 0, MS_BIND, 0)), has("/y/three"), has("/x/three"), say("unlink it", unlink("/y/three")), say("a file on a folder", mount("/x/one", "/z", 0, MS_BIND, 0)), say("undo", umount("/y/three")), has("/y/three");
    mkdir("/x/in/m", 0755), say("a mount inside", mount("m", "/x/in/m", "tmpfs", 0, 0)), put("/x/in/m/deep"), mkdir("/q", 0755), mkdir("/r", 0755);
    say("bind without", mount("/x", "/q", 0, MS_BIND, 0)), has("/q/in/m/deep"), say("bind all", mount("/x", "/r", 0, MS_BIND | MS_REC, 0)), has("/r/in/m/deep"), say("umount with one inside", umount("/r")), say("lazily", umount2("/r", MNT_DETACH)), has("/r/one"), has("/x/in/m/deep");
    // read-only
    say("read-only bind", mount(0, "/q", 0, MS_REMOUNT | MS_BIND | MS_RDONLY, 0)), say("write there", open("/q/new", O_CREAT | O_WRONLY, 0644)), say("chmod there", chmod("/q/one", 0600)), say("unlink there", unlink("/q/one")), say("access", access("/q/one", W_OK)), say("but here", access("/x/one", W_OK));
    say("and back", mount(0, "/q", 0, MS_REMOUNT | MS_BIND, 0)), say("write there", close(open("/q/new", O_CREAT | O_WRONLY, 0644)));
    fd = open("/q/new", O_WRONLY), say("open for writing", fd >= 0), say("write", write(fd, "x", 1)), close(fd);
    say("remount what isn't a mount", mount(0, "/x/in", 0, MS_REMOUNT, 0)), say("make private", mount(0, "/", 0, MS_REC | MS_PRIVATE, 0));
    // moving
    mkdir("/to", 0755), say("move", mount("/x/in/m", "/to", 0, MS_MOVE, 0)), has("/to/deep"), has("/x/in/m/deep"), say("move what isn't one", mount("/x", "/to", 0, MS_MOVE, 0));
    mkdir("/to/below", 0755), say("into itself", mount("/to", "/to/below", 0, MS_MOVE, 0)), say("over another", mount("n", "/to", "tmpfs", 0, 0)), has("/to/deep"), say("take it off", umount("/to")), has("/to/deep");
    // in use while it goes
    fd = open("/to/deep", O_RDONLY), chdir("/to"), say("busy", umount("/to")), say("lazily", umount2("/to", MNT_DETACH));
    char b[20] = {0}; say("read on", read(fd, b, 10)), puts(b), cwd(), say("make there", close(open("late", O_CREAT | O_WRONLY, 0644))), say("find it", access("late", F_OK)), close(fd), chdir("/"), say("not here", access("/to/late", F_OK)), say("not a mount", umount("/to"));
    say("chroot out of the way", chroot("/x")), cwd(), say("up", same("/..", "/")), has("/one"), say("the cwd is outside", access("y", F_OK)), say("in", chdir("/in")), cwd();
    tcdrain(1);
    sizes(), tcdrain(1);
    kept(), tcdrain(1);
    attributes(), tcdrain(1);
    return 0;
}
