// Extended attributes don't work yet. This checks that flistxattr says so: an empty list for a file that has none, a refusal for
// every other, and nothing on the disk touched. Run by test/flistxattr.sh with a disposable ext4 image.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { printf("failed line %d: %s, errno %d\n", __LINE__, #x, errno); exit(1); } } while (0)

static void check(int fd, int error) {
    char buf = '!';
    for (int read = 0; read <= 1; read++) {
        errno = 0;
        ssize_t n = flistxattr(fd, read ? &buf : NULL, read);
        CHECK(error ? n == -1 && errno == error : n == 0);
        CHECK(buf == '!');
    }
}

static void file(const char *path, int flags, int error) {
    int fd = open(path, flags, 0600);
    CHECK(fd >= 0);
    check(fd, error);
    CHECK(close(fd) == 0);
    check(fd, EBADF);
}

int main(void) {
    mkdir("/dev", 0755);
    mkdir("/w", 0755);
    CHECK(!mount("dev", "/dev", "devtmpfs", 0, NULL));
    CHECK(!mount("/dev/vda", "/w", "ext4", 0, NULL));
    file("/w/plain", O_RDONLY, 0);
    file("/w/inline", O_RDONLY, ENOTSUP);
    file("/w/external", O_RDONLY, ENOTSUP);
    file("/w/new", O_WRONLY | O_CREAT | O_EXCL, 0);
    file("/ram", O_RDWR | O_CREAT | O_EXCL, 0);
    file("/w/plain", O_PATH, EBADF);
    file("/w", O_RDONLY | O_DIRECTORY, ENOTSUP);
    file("/dev/null", O_RDONLY, ENOTSUP);
    check(-1, EBADF);
    int fd = open("/w/plain", O_RDWR);
    CHECK(fd >= 0);
    CHECK(fsetxattr(fd, "user.test", "v", 1, 0) == -1 && errno == ENOTSUP);
    check(fd, 0);
    CHECK(!close(fd));
    CHECK(!umount("/w"));
    puts("flistxattr checks passed");
    return 0;
}
