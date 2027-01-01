// A block of a file that the disk refuses to write: who hears of it? The first block of /w/bad is that one, see
// test/lost.sh. Prints what each call says, the same on bernel and Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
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
    // Two have it open: one's `fsync` doesn't take the news from the other.
    int e = file("/w/bad");
    pwrite(d, block, 4096, 0);
    say("fsync of who wrote it", fsync(d));
    say("fsync of another who has it open", fsync(e));
    say("fsync of the first again", fsync(d));
    say("fsync of the other again", fsync(e));
    pwrite(d, block, 4096, 0), sync();
    int h = file("/w/bad");
    say("fsync of who opened it after sync", fsync(h));
    int i = file("/w/bad");
    say("fsync of who opened it after that", fsync(i));
    say("fsync of who wrote it", fsync(d));
    say("sync_file_range of the other", sync_file_range(e, 0, 0, whole));
    say("fsync after that", fsync(e));
    pwrite(d, block, 4096, 0);
    say("sync_file_range that only starts it", sync_file_range(d, 0, 0, SYNC_FILE_RANGE_WRITE));
    fsync(d), fsync(e), fsync(h), fsync(i);
    // A file that gets all blocks, so also the bad one. What it couldn't keep is free again once it is gone.
    close(d), close(e), close(g), close(h), close(i), unlink("/w/bad"), unlink("/w/good"), syncfs(a);
    // Where a file begins depends on the processor here, and the last blocks are never given out. Begun on the first one it gets
    // the bad one.
    cpu_set_t first; CPU_ZERO(&first), CPU_SET(0, &first), sched_setaffinity(0, sizeof first, &first);
    struct statvfs before, after; statvfs("/w", &before);
    e = file("/w/all"), pwrite(e, block, 4096, 0), fsync(e), close(e);
    d = file("/w/all"); while (write(d, block, 4096) == 4096) ;
    say("fsync of a file with all blocks", fsync(d));
    for (long k = 0; pwrite(d, block, 4096, k * 4096) == 4096 && k < 30000; k++) if (lseek(d, 0, SEEK_END) <= k * 4096 + 4096) break;
    say("fsync of it, written once more", fsync(d));
    close(d), unlink("/w/all"), sync(), sync(), statvfs("/w", &after);
    errno = EIO, say("as much room as before", before.f_bavail == after.f_bavail && before.f_bfree == after.f_bfree ? 0 : -1);
    if (before.f_bavail != after.f_bavail || before.f_bfree != after.f_bfree) printf("room %ld %ld, then %ld %ld\n", (long)before.f_bavail, (long)before.f_bfree, (long)after.f_bavail, (long)after.f_bfree);
    printf("lost ends\n"), fflush(stdout), tcdrain(1);
    close(a), close(b), close(c);
    umount("/w"), reboot(RB_AUTOBOOT);
}
