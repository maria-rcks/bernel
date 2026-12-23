// Mounts the way init systems and containers use them, printed so that the output can be compared with Linux: a new root
// moved over the first one, chroot, pivot_root in both its usual forms, bind mounts, remounting and lazy unmounting.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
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
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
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
    return 0;
}
