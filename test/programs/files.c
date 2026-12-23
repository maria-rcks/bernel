// Pipes, descriptors and sleep, printed so that the output can be compared with Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static char big[1 << 17];
int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IONBF, 0);
    int p[2];
    say("pipe", pipe(p));
    printf("ends %d %d\n", p[0], p[1]);
    char b[64] = {0};
    say("write", write(p[1], "abcdef", 6));
    say("read some", read(p[0], b, 4));
    say("read the rest", read(p[0], b + 4, 60));
    puts(b);
    say("read the wrong end", read(p[1], b, 1));
    say("write the wrong end", write(p[0], b, 1));
    say("write to nowhere", write(p[1], (void *)8, 4));
    say("read to nowhere", (write(p[1], "xy", 2), read(p[0], (void *)8, 2)));
    say("still there", read(p[0], b, 2));
    say("pread a pipe", pread(p[0], b, 1, 0));
    say("dup", dup(p[1]));
    say("dup2", dup2(p[1], 20));
    say("dup2 to itself", dup2(20, 20));
    say("dup3 to itself", dup3(20, 20, 0));
    say("dup2 of nothing", dup2(99, 5));
    say("close", close(p[1]));
    say("close again", close(p[1]));
    say("write through the copy", write(20, "still open", 10));
    say("read it", read(p[0], b, 64));
    close(20), close(5);
    say("end after the last writer", read(p[0], b, 64));
    say("bad pipe flags", pipe2(p, 1));
    say("pipe to nowhere", syscall(SYS_pipe, 8));
    say("nonblocking", pipe2(p, O_NONBLOCK));
    say("read an empty one", read(p[0], b, 1));
    long n = 0, w;
    while ((w = write(p[1], big, sizeof big)) > 0) n += w;
    say("fits", n), say("then", w);
    say("a small write needs room for all", (read(p[0], big, 100), write(p[1], big, 200)));
    say("read a frame", read(p[0], big, 4096));
    say("now it fits", write(p[1], big, 200));
    say("open nothing", open("/nothing", O_RDONLY));
    int f = open(argv[0], O_RDONLY);
    say("open itself", f >= 0);
    say("starts with", (read(f, b, 4), b[0] == 0x7f && b[1] == 'E'));
    say("goes on", (read(f, b, 1), b[0]));
    say("pread", (pread(f, b, 3, 1), b[0] == 'E' && b[2] == 'F'));
    say("and the position stays", (read(f, b, 1), b[0]));
    say("write a read-only file", write(f, b, 1));
    struct timespec t = {0, 20000000}, a, z;
    clock_gettime(CLOCK_MONOTONIC, &a);
    say("sleep", nanosleep(&t, 0));
    clock_gettime(CLOCK_MONOTONIC, &z);
    long us = (z.tv_sec - a.tv_sec) * 1000000 + (z.tv_nsec - a.tv_nsec) / 1000;
    say("long enough", us >= 20000), say("not far too long", us < 100000);
    t.tv_nsec = 1000000000;
    say("sleep badly", nanosleep(&t, 0));
    tcdrain(1);
    return 0;
}
