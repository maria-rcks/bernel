// A block of a file that the disk refuses to write: who hears of it? The first block of /w/bad is that one, see
// test/lost.sh. Prints what each call says, the same on bernel and Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
static char block[4096];
static void say(const char *what, int r) { printf("%-52s %s\n", what, r < 0 ? strerror(errno) : "fine"); }
static int file(const char *path) { int d = open(path, O_RDWR | O_CREAT, 0644); if (d < 0) say(path, d); return d; }
static void put(const char *path) { int d = file(path); memset(block, block[0] + 1, sizeof block); if (pwrite(d, block, 4096, 0) != 4096) say("write", -1); close(d); }
int main(void) {
    mkdir("/w", 0755), mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0);
    if (mount("/dev/vda", "/w", "ext4", 0, 0)) say("mount", -1);
    int whole = SYNC_FILE_RANGE_WAIT_BEFORE | SYNC_FILE_RANGE_WRITE | SYNC_FILE_RANGE_WAIT_AFTER;
    int a = open("/w", O_RDONLY);
    put("/w/good"), say("syncfs, nothing lost", syncfs(a));
    put("/w/bad"), say("syncfs, a file lost its bytes", syncfs(a));
    say("syncfs again", syncfs(a));
    int b = open("/w", O_RDONLY);
    say("syncfs of somebody who came after it was told", syncfs(b));
    put("/w/bad"), sync();
    int c = open("/w", O_RDONLY);
    say("syncfs of somebody who came before it was told", syncfs(c));
    say("syncfs again", syncfs(c));
    say("syncfs of who was there all the time", syncfs(a));
    say("syncfs again", syncfs(a));
    int d = file("/w/bad"), g = file("/w/good");
    fsync(d);
    pwrite(d, block, 4096, 0), pwrite(g, block, 4096, 0);
    say("sync_file_range of the good one", sync_file_range(g, 0, 0, whole));
    say("sync_file_range of the bad one", sync_file_range(d, 0, 0, whole));
    say("fsync of the good one", fsync(g));
    pwrite(d, block, 4096, 0);
    say("fsync of the bad one", fsync(d));
    say("fsync again", fsync(d));
    pwrite(d, block, 4096, 8192);
    say("sync_file_range of another block of it", sync_file_range(d, 8192, 4096, whole));
    say("fsync after that", fsync(d));
    say("syncfs after all", syncfs(b));
    printf("lost ends\n"), fflush(stdout), tcdrain(1);
    close(a), close(b), close(c), close(d), close(g);
    umount("/w"), reboot(RB_AUTOBOOT);
}
