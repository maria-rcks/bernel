// Locks on files, all three sorts, and pipes with names. Every line must be the same as on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { if (r < 0) printf("%s: %ld %s\n", what, r, strerror(errno)); else printf("%s: %ld \n", what, r); }
static int lk(int f, int cmd, int type, int whence, long start, long len) { struct flock l = {.l_type = type, .l_whence = whence, .l_start = start, .l_len = len}; return fcntl(f, cmd, &l); }
static int me;
static void ask(const char *what, int f, int cmd, int type, long start, long len) {
    struct flock l = {.l_type = type, .l_start = start, .l_len = len}; int r = fcntl(f, cmd, &l);
    if (r) say(what, r); else if (l.l_type == F_UNLCK) printf("%s: free\n", what); else printf("%s: %s, %ld and %ld bytes, whence %d, by %s\n", what, l.l_type == F_RDLCK ? "read" : "write", (long)l.l_start, (long)l.l_len, l.l_whence, l.l_pid == -1 ? "a file" : l.l_pid == me ? "the first" : "another");
}
// runs in another process, to see what that finds
#define ELSEWHERE(...) do { fflush(stdout); int p_ = fork(), x_; if (!p_) { __VA_ARGS__; fflush(stdout); _exit(0); } waitpid(p_, &x_, 0); } while (0)
static void nothing(int s) {}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

static void records(void) {
    int f = open("a", O_CREAT | O_RDWR, 0644), r = open("a", O_RDONLY), w = open("a", O_WRONLY), g; me = getpid(); ftruncate(f, 1000);
    say("write", lk(f, F_SETLK, F_WRLCK, SEEK_SET, 10, 10)), ask("own", f, F_GETLK, F_WRLCK, 0, 0);
    ELSEWHERE(ask("all", f, F_GETLK, F_RDLCK, 0, 0), ask("before", f, F_GETLK, F_WRLCK, 0, 10), ask("after", f, F_GETLK, F_WRLCK, 20, 0), say("try", lk(f, F_SETLK, F_RDLCK, SEEK_SET, 19, 1)), say("beside", lk(f, F_SETLK, F_WRLCK, SEEK_SET, 20, 1)));
    say("cut a hole", lk(f, F_SETLK, F_UNLCK, SEEK_SET, 13, 3)); ELSEWHERE(ask("first", f, F_GETLK, F_WRLCK, 0, 0), ask("hole", f, F_GETLK, F_WRLCK, 13, 3), ask("second", f, F_GETLK, F_WRLCK, 13, 0));
    say("fill it", lk(f, F_SETLK, F_WRLCK, SEEK_SET, 13, 3)); ELSEWHERE(ask("one again", f, F_GETLK, F_WRLCK, 0, 0));
    say("read in the middle", lk(f, F_SETLK, F_RDLCK, SEEK_SET, 14, 2)); ELSEWHERE(ask("middle, read", f, F_GETLK, F_RDLCK, 14, 2), ask("middle, write", f, F_GETLK, F_WRLCK, 14, 2), ask("end", f, F_GETLK, F_RDLCK, 15, 0), say("share", lk(f, F_SETLK, F_RDLCK, SEEK_SET, 14, 2)));
    lseek(f, 100, SEEK_SET), say("from here", lk(f, F_SETLK, F_WRLCK, SEEK_CUR, 5, 5)), say("from the end", lk(f, F_SETLK, F_WRLCK, SEEK_END, -10, 0)), say("backwards", lk(f, F_SETLK, F_WRLCK, SEEK_SET, 300, -50)); ELSEWHERE(ask("here", f, F_GETLK, F_WRLCK, 90, 100), ask("back", f, F_GETLK, F_WRLCK, 200, 200), ask("end", f, F_GETLK, F_WRLCK, 500, 0));
    say("before the start", lk(f, F_SETLK, F_WRLCK, SEEK_SET, -1, 5)), say("too far back", lk(f, F_SETLK, F_WRLCK, SEEK_SET, 5, -6)), say("just", lk(f, F_SETLK, F_WRLCK, SEEK_SET, 5, -5)), say("past the last", lk(f, F_SETLK, F_WRLCK, SEEK_SET, 0x7fffffffffffffff, 2)), say("the last", lk(f, F_SETLK, F_WRLCK, SEEK_SET, 0x7fffffffffffffff, 1)), say("sum too large", lk(f, F_SETLK, F_WRLCK, SEEK_CUR, 0x7fffffffffffffff, 1));
    say("no such type", lk(f, F_SETLK, 7, 0, 0, 0)), say("no such start", lk(f, F_SETLK, F_WRLCK, 9, 0, 0)), say("ask for none", lk(f, F_GETLK, F_UNLCK, 0, 0, 0)), say("bad address", fcntl(f, F_SETLK, 8)), say("bad file", lk(99, F_SETLK, F_WRLCK, 0, 0, 0)), say("write on one to read", lk(r, F_SETLK, F_WRLCK, 0, 0, 1)), say("read on one to write", lk(w, F_SETLK, F_RDLCK, 0, 0, 1));
    // any descriptor closed ends them all; a child has none, a program that is replaced keeps them
    g = open("a", O_RDONLY), close(g); ELSEWHERE(ask("closed another", f, F_GETLK, F_WRLCK, 0, 0)); lk(f, F_SETLK, F_WRLCK, 0, 0, 0), g = dup(f), close(g); ELSEWHERE(ask("closed a copy", f, F_GETLK, F_WRLCK, 0, 0)); lk(f, F_SETLK, F_WRLCK, 0, 0, 0), dup2(1, r); ELSEWHERE(ask("replaced one", f, F_GETLK, F_WRLCK, 0, 0));
    int go[2]; pipe(go); char c; int k = fork(), x; if (!k) { lk(f, F_SETLK, F_WRLCK, 0, 0, 0), write(go[1], "", 1), pause(); } read(go[0], &c, 1), ask("a child's", f, F_GETLK, F_WRLCK, 0, 0), kill(k, 9), waitpid(k, &x, 0), ask("it ended", f, F_GETLK, F_WRLCK, 0, 0);
    // waiting, with a signal and without
    k = fork(); if (!k) { lk(f, F_SETLK, F_WRLCK, 0, 0, 0), write(go[1], "", 1), usleep(60000), lk(f, F_SETLK, F_UNLCK, 0, 0, 0), pause(); } read(go[0], &c, 1); double t = now(); say("wait", lk(f, F_SETLKW, F_WRLCK, 0, 0, 0)), say("long enough", now() - t > 0.03), kill(k, 9), waitpid(k, &x, 0), lk(f, F_SETLK, F_UNLCK, 0, 0, 0);
    // The alarm comes again and again: on a busy machine the first may be over before this waits.
    k = fork(); if (!k) { lk(f, F_SETLK, F_WRLCK, 0, 0, 0), write(go[1], "", 1), pause(); } read(go[0], &c, 1); struct sigaction a = {.sa_handler = nothing}; sigaction(SIGALRM, &a, 0), ualarm(30000, 30000), say("interrupted", lk(f, F_SETLKW, F_WRLCK, 0, 0, 0)), a.sa_flags = SA_RESTART, sigaction(SIGALRM, &a, 0), ualarm(20000, 0); if (!fork()) usleep(60000), kill(k, 9), _exit(0); say("started over", lk(f, F_SETLKW, F_WRLCK, 0, 0, 0)); while (wait(&x) > 0);
    // a circle
    lk(f, F_SETLK, F_UNLCK, 0, 0, 0), lk(f, F_SETLK, F_WRLCK, 0, 0, 1); k = fork(); if (!k) { lk(f, F_SETLK, F_WRLCK, 0, 1, 1), write(go[1], "", 1), _exit(lk(f, F_SETLKW, F_WRLCK, 0, 0, 1) != 0); } read(go[0], &c, 1), usleep(30000), say("circle", lk(f, F_SETLKW, F_WRLCK, 0, 1, 1)), lk(f, F_SETLK, F_UNLCK, 0, 0, 1), waitpid(k, &x, 0), say("the other", x), close(f), close(w), close(go[0]), close(go[1]);
}
static void files(void) {
    int f = open("b", O_CREAT | O_RDWR, 0644), g = open("b", O_RDWR), h; me = getpid();
    say("of a file", lk(f, F_OFD_SETLK, F_WRLCK, 0, 0, 10)), ask("by another", g, F_OFD_GETLK, F_RDLCK, 0, 0), say("try", lk(g, F_OFD_SETLK, F_WRLCK, 0, 5, 1)), say("of the process", lk(g, F_SETLK, F_WRLCK, 0, 5, 1)), h = dup(f), close(f), ask("a copy has it", g, F_OFD_GETLK, F_RDLCK, 0, 0); ELSEWHERE(say("a child, too", lk(h, F_OFD_SETLK, F_RDLCK, 0, 0, 10))); ask("now to read", g, F_OFD_GETLK, F_WRLCK, 0, 0), close(h), ask("closed", g, F_OFD_GETLK, F_WRLCK, 0, 0);
    struct flock l = {.l_type = F_WRLCK, .l_pid = 5}; say("with a process", fcntl(g, F_OFD_SETLK, &l)); lk(g, F_SETLK, F_WRLCK, 0, 0, 0), f = open("b", O_RDWR), ask("a process's", f, F_OFD_GETLK, F_WRLCK, 0, 0), close(f), close(g);
    f = open("b", O_RDWR), g = open("b", O_RDONLY), say("whole", flock(f, LOCK_EX)), say("another", flock(g, LOCK_SH | LOCK_NB)), say("records don't mind", lk(g, F_SETLK, F_RDLCK, 0, 0, 0)), say("again", flock(f, LOCK_EX | LOCK_NB)), say("to share", flock(f, LOCK_SH)), say("another", flock(g, LOCK_SH | LOCK_NB)), say("alone", flock(f, LOCK_EX | LOCK_NB)), say("lost it", flock(g, LOCK_EX | LOCK_NB)), say("free", flock(g, LOCK_UN)), say("free twice", flock(g, LOCK_UN)), say("nonsense", flock(g, 3)), say("bad file", flock(99, LOCK_SH));
    int x, k = fork(); if (!k) { flock(g, LOCK_EX), usleep(50000), _exit(0); } usleep(20000), h = open("b", O_RDONLY), say("a child took it", flock(h, LOCK_EX | LOCK_NB)), say("so we have it", flock(g, LOCK_EX | LOCK_NB)), waitpid(k, &x, 0), say("still", flock(h, LOCK_EX | LOCK_NB)), close(g), say("closed", flock(h, LOCK_EX | LOCK_NB)), close(h), close(f);
}
// everybody adds to one number, each time under a lock of one of the sorts, and records of single bytes are taken in all orders
static void crowd(void) {
    int n = 12, x, bad = 0; for (int sort = 0; sort < 3; sort++) {
        int z = open("n", O_CREAT | O_RDWR | O_TRUNC, 0644); long v = 0; write(z, &v, 8); for (int i = 0; i < n; i++) if (!fork()) { int f = open("n", O_RDWR); for (int j = 0; j < 200; j++) { long u; int e = sort == 0 ? lk(f, F_SETLKW, F_WRLCK, 0, 0, 8) : sort == 1 ? lk(f, F_OFD_SETLKW, F_WRLCK, 0, 0, 8) : flock(f, LOCK_EX); if (e) _exit(1); pread(f, &u, 8, 0), u++; if (j % 16 == 0) usleep(50); pwrite(f, &u, 8, 0); if (sort == 0) lk(f, F_SETLK, F_UNLCK, 0, 0, 8); else if (sort == 1) lk(f, F_OFD_SETLK, F_UNLCK, 0, 0, 8); else flock(f, LOCK_UN); } _exit(0); }
        while (wait(&x) > 0) bad += !!x; pread(z, &v, 8, 0), printf("added up: %ld, wrong %d\n", v, bad), close(z);
    }
    for (int i = 0; i < n; i++) if (!fork()) { int f = open("n", O_RDWR); srand(i); for (int j = 0; j < 2000; j++) lk(f, F_SETLK, (int[]){F_RDLCK, F_WRLCK, F_UNLCK}[rand() % 3], 0, rand() % 40, rand() % 12); _exit(0); } while (wait(&x) > 0) bad += !!x; int f = open("n", O_RDWR); ask("all gone", f, F_GETLK, F_WRLCK, 0, 0), close(f);
}
static void ready(const char *what, int f) { struct pollfd p = {f, POLLIN | POLLOUT, 0}; poll(&p, 1, 0); printf("%s: ready %x\n", what, p.revents); }
static void pipes(void) {
    char b[70000]; int x, r, w, k; struct stat s; say("make", mkfifo("p", 0640)), say("again", mkfifo("p", 0640)), stat("p", &s), printf("%o %ld\n", s.st_mode, (long)s.st_size); signal(SIGPIPE, SIG_IGN);
    say("nobody reads", open("p", O_WRONLY | O_NONBLOCK)), r = open("p", O_RDONLY | O_NONBLOCK), say("to read", r >= 0), ready("nobody wrote", r), say("read", read(r, b, 9)), w = open("p", O_WRONLY | O_NONBLOCK), say("to write", w >= 0), ready("empty", r), ready("room", w), say("read", read(r, b, 9)), say("write", write(w, "hello", 5)), ready("full", r), say("a part", read(r, b, 2)), fstat(r, &s), printf("%o %ld\n", s.st_mode, (long)s.st_nlink), say("seek", lseek(r, 0, SEEK_SET)), say("read on the wrong side", read(w, b, 1)), say("write on the wrong side", write(r, b, 1));
    close(w), ready("gone", r), say("the rest", read(r, b, 9)), say("end", read(r, b, 9)), w = open("p", O_WRONLY), ready("another", r), say("nothing yet", read(r, b, 9)), close(r), say("nobody reads", write(w, "x", 1)), ready("broken", w), close(w);
    r = open("p", O_RDWR), say("both", r >= 0), say("to itself", write(r, "me", 2)), say("back", read(r, b, 9)), ready("both", r), close(r), r = open("p", O_RDONLY | O_NONBLOCK), say("nothing is kept", read(r, b, 9)), close(r);
    // opening waits for the other side
    fflush(stdout); if (!(k = fork())) { usleep(40000); int f = open("p", O_WRONLY); write(f, "late", 4), _exit(0); } double t = now(); r = open("p", O_RDONLY), say("waited to read", now() - t > 0.02), say("read", read(r, b, 9)), waitpid(k, &x, 0), say("end", read(r, b, 9)), close(r); if (!(k = fork())) { usleep(40000); int f = open("p", O_RDONLY); _exit(read(f, b, 9)); } t = now(), w = open("p", O_WRONLY), say("waited to write", now() - t > 0.02), write(w, "seven..", 7), waitpid(k, &x, 0), say("it read", WEXITSTATUS(x)), close(w);
    if (!(k = fork())) { usleep(40000), close(open("p", O_WRONLY)), _exit(0); } r = open("p", O_RDONLY), say("one that only looked in", read(r, b, 9)), close(r), waitpid(k, &x, 0); struct sigaction a = {.sa_handler = nothing}; sigaction(SIGALRM, &a, 0), ualarm(30000, 30000), say("interrupted", open("p", O_RDONLY)), ualarm(0, 0), say("nobody is left", open("p", O_WRONLY | O_NONBLOCK));
    chmod("p", 0), unlink("p"), mkfifo("q", 0600), r = open("q", O_RDWR), unlink("q"), say("without a name", write(r, "x", 1)), say("still", read(r, b, 9)), close(r);
    // many bytes from many writers, whole lines only
    // The other end stays open until all are there: else the first could be done before the last begin, which looks like the end.
    int all_there[2], hold; char one; pipe(all_there), mkfifo("m", 0600), hold = open("m", O_RDWR); for (int i = 0; i < 8; i++) if (!fork()) { int f = open("m", O_WRONLY); close(hold), write(all_there[1], "", 1); char l[101]; memset(l, 'a' + i, 100), l[99] = '\n'; for (int j = 0; j < 500; j++) if (write(f, l, 100) != 100) _exit(1); _exit(0); } int f = open("m", O_RDONLY), bad = 0; for (int i = 0; i < 8; i++) read(all_there[0], &one, 1); close(hold); long all = 0, z, h = 0; while ((z = read(f, b + h, sizeof b - h)) > 0) { all += z, z += h, h = 0; while (z - h >= 100) { for (int j = 1; j < 99; j++) if (b[h + j] != b[h]) { bad++; break; } h += 100; } memmove(b, b + h, z - h), h = z - h; } while (wait(&x) > 0) bad += !!x; printf("from many: %ld, wrong %d\n", all, bad);
}
// `flock` on a pipe without a name: both ends are one thing, and another pipe is another. And what Linux no longer looks at.
static void bare(void) {
    int p[2], q[2]; pipe(p), pipe(q); say("one end", flock(p[0], LOCK_EX | LOCK_NB)), say("the other", flock(p[1], LOCK_SH | LOCK_NB)), say("another pipe", flock(q[1], LOCK_EX | LOCK_NB)); ELSEWHERE(say("a child has it too", flock(p[0], LOCK_EX | LOCK_NB)));
    close(p[0]), say("closed", flock(p[1], LOCK_EX | LOCK_NB)), say("let go", flock(p[1], LOCK_UN)), say("mandatory", flock(q[0], 32 | 64)), say("on nothing", flock(99, 32)), say("nothing", flock(99, LOCK_SH)), say("no such", flock(q[0], 16));
}
int main(void) {
    setvbuf(stdout, 0, _IOLBF, 0); mkdir("/l", 0755), mount("none", "/l", "tmpfs", 0, 0), chdir("/l");
    puts("== records"), records(), puts("== open files"), files(), puts("== crowd"), crowd(), puts("== pipes"), pipes(), puts("== pipes without a name"), bare(), tcdrain(1); return 0;
}
