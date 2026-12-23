// Types on a pseudoterminal and prints what comes out on both sides. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static int master, slave;
static struct termios plain;

static void show(const char *what, const char *b, long n) {
    printf("%s ", what);
    if (n < 0) { printf("%s\n", strerror(errno)); return; }
    printf("%ld \"", n);
    for (long i = 0; i < n; i++) {
        unsigned char c = b[i];
        if (c == '\n') printf("\\n"); else if (c == '\r') printf("\\r"); else if (c == '\t') printf("\\t"); else if (c == '\b') printf("\\b");
        else if (c < 32 || c > 126) printf("\\x%02x", c); else putchar(c);
    }
    printf("\"\n");
}
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static void drain(int fd, const char *what) {
    static char b[8192];
    fcntl(fd, F_SETFL, O_RDWR | O_NONBLOCK);
    long all = 0, n;
    while ((n = read(fd, b + all, sizeof b - all)) > 0) all += n;
    fcntl(fd, F_SETFL, O_RDWR);
    if (all > 200) printf("%s %ld bytes, ending in %02x\n", what, all, (unsigned char)b[all - 1]);
    else show(what, b, all);
}
// Reads one piece after the other, so lines stay apart.
static void pieces(void) {
    char b[8192];
    fcntl(slave, F_SETFL, O_RDWR | O_NONBLOCK);
    for (int i = 0; i < 6; i++) {
        long n = read(slave, b, sizeof b);
        if (n > 200) { printf("    read %ld bytes, ending in %02x\n", n, (unsigned char)b[n - 1]); continue; }
        show("    read", b, n);
        if (n < 0) break;
    }
    fcntl(slave, F_SETFL, O_RDWR);
}
static void set(tcflag_t in, tcflag_t out, tcflag_t line, tcflag_t line_off) {
    struct termios t = plain;
    t.c_iflag |= in, t.c_oflag |= out, t.c_lflag |= line, t.c_lflag &= ~line_off;
    tcsetattr(slave, TCSAFLUSH, &t);
}
static void type(const char *what, const char *keys, int n) {
    if (n == 0) n = strlen(keys);
    printf("%s: typed %ld\n", what, (long)write(master, keys, n));
    // Linux brings typed bytes over in the background.
    usleep(20000);
    drain(master, "    echo");
    pieces();
}
static void settings(const char *what, int fd) {
    struct termios t;
    if (tcgetattr(fd, &t)) { say(what, -1); return; }
    // The console's speed is that of the port, which the kernels set differently.
    printf("%s: %o %o %o %o, keys", what, t.c_iflag, t.c_oflag, fd ? t.c_cflag : t.c_cflag & CSIZE, t.c_lflag);
    for (int i = 0; i < 17; i++) printf(" %d", t.c_cc[i]);
    printf("\n");
}
static volatile int got[65];
static void hit(int s) { got[s]++; }
static void catch(int s, int restart) { struct sigaction a = {.sa_handler = hit, .sa_flags = restart ? SA_RESTART : 0}; sigaction(s, &a, 0); }
static void polls(const char *what, int fd) { struct pollfd p = {fd, POLLIN | POLLOUT, 0}; int n = poll(&p, 1, 0); printf("%s: poll %d %x\n", what, n, p.revents); }
static void pair(void) {
    int n, zero = 0; char name[32];
    master = open("/dev/ptmx", O_RDWR | O_NOCTTY);
    ioctl(master, TIOCSPTLCK, &zero), ioctl(master, TIOCGPTN, &n);
    sprintf(name, "/dev/pts/%d", n), slave = open(name, O_RDWR | O_NOCTTY);
}
static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }

int main(int argc, char **argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0), mkdir("/dev/pts", 0755);
    say("mount devpts", mount("pts", "/dev/pts", "devpts", 0, 0));
    settings("the console", 0);
    say("the console is a terminal", isatty(0));
    say("no terminal of its own", open("/dev/tty", O_RDWR));

    int n = -1, zero = 0; char name[32], b[8192];
    master = open("/dev/ptmx", O_RDWR | O_NOCTTY);
    say("number", ioctl(master, TIOCGPTN, &n));
    sprintf(name, "/dev/pts/%d", n);
    puts(name);
    say("locked", open(name, O_RDWR | O_NOCTTY));
    polls("master alone", master);
    fcntl(master, F_SETFL, O_RDWR | O_NONBLOCK), show("master alone", b, read(master, b, 9));
    say("unlock", ioctl(master, TIOCSPTLCK, &zero));
    slave = open(name, O_RDWR | O_NOCTTY);
    struct stat st; fstat(slave, &st);
    printf("device %x, kind %o\n", (int)st.st_rdev, st.st_mode & S_IFMT);
    settings("a new one", slave), settings("from the master", master);
    struct winsize w = {1, 1, 1, 1}; ioctl(slave, TIOCGWINSZ, &w); printf("size %d %d\n", w.ws_row, w.ws_col);
    polls("master", master), polls("slave", slave);
    tcgetattr(slave, &plain);
    plain.c_iflag &= ~IUTF8;

    set(0, 0, 0, 0);
    type("a line", "hello\r", 0);
    type("two lines and a rest", "one\ntwo\nthr", 0);
    type("the rest", "ee\n", 0);
    type("erase", "abc\177\177x\r", 0);
    type("erase too much", "a\177\177\177b\r", 0);
    type("erase a word", "one two,  three  \027\027x\r", 0);
    type("erase a line", "gone\025kept\r", 0);
    type("erase a tab", "ab\tc\177\177\177d\r", 0);
    type("erase a control byte", "a\001\177b\r", 0);
    type("end of file", "\004", 0);
    type("a line without its end", "part\004", 0);
    type("the end behind a line", "x\n\004y\n", 0);
    type("a key taken as it is", "\026\003\026\177a\r", 0);
    type("show again", "abc\022d\r", 0);
    type("a zero", "a\0b\r", 4);
    type("high bytes", "\303\251\177\r", 0);
    set(IUTF8, 0, 0, 0), type("one character of two bytes", "a\303\251\177\r", 0);
    set(0, 0, 0, ECHO), type("no echo", "abc\177\r", 0);
    set(0, 0, ECHONL, ECHO), type("only the end", "abc\r", 0);
    set(0, 0, 0, ECHOCTL), type("control bytes as they are", "a\001\177b\r", 0);
    set(0, 0, 0, ECHOE), type("erase without erasing", "abc\177\r", 0);
    set(0, 0, 0, ECHOKE), type("kill without erasing", "abc\025d\r", 0);
    set(0, 0, 0, ECHOK), type("kill without either", "abc\025d\r", 0);
    set(INLCR, 0, 0, 0), type("newline as return", "a\nb\r", 0);
    set(IGNCR, 0, 0, 0), type("no return", "a\rb\n", 0);
    set(ISTRIP, 0, 0, 0), type("seven bits", "\341\r", 0);
    set(0, 0, 0, IEXTEN), type("no extras", "a b\027\026\r", 0);
    set(0, 0, 0, ISIG), type("no signals", "\003\032\r", 0);
    { struct termios t = plain; t.c_cc[VEOL] = ';', t.c_cc[VEOL2] = ','; tcsetattr(slave, TCSANOW, &t); type("other ends", "a;b,c\r", 0); }

    set(0, 0, 0, ICANON), type("raw", "a\177\004\r\n", 0);
    { struct termios t = plain; cfmakeraw(&t); tcsetattr(slave, TCSANOW, &t); type("rawer", "a\003\r\n\021\023", 0); }
    set(0, 0, 0, 0), printf("typed %ld\n", (long)write(master, "abc", 3)), usleep(20000);
    { struct termios t = plain; t.c_lflag &= ~ICANON; tcsetattr(slave, TCSANOW, &t); }
    drain(master, "echo"), pieces();
    printf("typed %ld\n", (long)write(master, "abc", 3)), usleep(20000);
    tcsetattr(slave, TCSANOW, &plain), pieces(), drain(master, "echo");

    // A line longer than fits, and more lines than fit.
    set(0, 0, 0, ECHO);
    memset(b, 'x', 5000), printf("typed %ld\n", (long)write(master, b, 5000)), usleep(20000), pieces();
    write(master, "\n", 1), usleep(20000), pieces();
    int count = 0; ioctl(slave, FIONREAD, &count), printf("waiting %d\n", count);
    write(master, "12345\n67", 8), usleep(20000), ioctl(slave, FIONREAD, &count), printf("waiting %d\n", count);
    show("a piece", b, read(slave, b, 3)), show("the rest", b, read(slave, b, 9));
    tcflush(slave, TCIFLUSH), write(master, "\n", 1), usleep(20000), pieces();

    // Output.
    set(0, 0, 0, 0);
    printf("written %ld\n", (long)write(slave, "a\nb\tc\r", 6)), drain(master, "output");
    set(0, OCRNL | ONLRET, 0, 0), write(slave, "a\r\n", 3), drain(master, "return as newline");
    set(0, ONOCR, 0, 0), write(slave, "\n\ra\r", 4), drain(master, "no return at the start");
    set(0, TAB3, 0, 0), write(slave, "\nab\tc\t", 6), drain(master, "tabs as spaces");
    { struct termios t = plain; t.c_oflag = 0; tcsetattr(slave, TCSANOW, &t); write(slave, "a\n\t", 3), drain(master, "as it is"); }
    set(0, 0, 0, 0);
    write(master, "\023", 1), usleep(20000), polls("stopped", slave);
    fcntl(slave, F_SETFL, O_RDWR | O_NONBLOCK), say("write while stopped", write(slave, "x", 1)), fcntl(slave, F_SETFL, O_RDWR);
    write(master, "\021", 1), usleep(20000), polls("goes on", slave), say("write", write(slave, "x", 1)), drain(master, "output");

    // Reads with a time.
    { struct termios t = plain; t.c_lflag &= ~(ICANON | ECHO); t.c_cc[VMIN] = 0, t.c_cc[VTIME] = 0; tcsetattr(slave, TCSAFLUSH, &t);
      show("nothing", b, read(slave, b, 9));
      t.c_cc[VTIME] = 2; tcsetattr(slave, TCSANOW, &t);
      long at = ms(); show("nothing after a while", b, read(slave, b, 9)); at = ms() - at; printf("in time: %d\n", at >= 180 && at < 3000);
      write(master, "ab", 2), usleep(20000), show("something", b, read(slave, b, 9));
      t.c_cc[VMIN] = 5; tcsetattr(slave, TCSANOW, &t);
      write(master, "abc", 3), at = ms(), show("too few", b, read(slave, b, 9)), at = ms() - at, printf("in time: %d\n", at >= 150 && at < 3000);
      t.c_cc[VTIME] = 0; tcsetattr(slave, TCSANOW, &t);
      write(master, "abc", 3), usleep(20000), polls("too few", slave), write(master, "de", 2), usleep(20000), polls("enough", slave), show("enough", b, read(slave, b, 9));
      if (!fork()) { usleep(50000), write(master, "123", 3), usleep(50000), write(master, "456", 3), _exit(0); }
      show("waited for", b, read(slave, b, 9)), wait(0); }

    // A session with jobs.
    set(0, 0, 0, 0), drain(master, "left");
    say("not my terminal", tcgetpgrp(slave));
    int status, pid = fork();
    if (!pid) {
        close(master), setsid();
        say("a leader without one", open("/dev/tty", O_RDWR));
        slave = open(name, O_RDWR);
        printf("front is me: %d, session %d\n", tcgetpgrp(slave) == getpid(), tcgetsid(slave) == getpid());
        int tty = open("/dev/tty", O_RDWR); say("now it has one", tty > 0);
        catch(SIGINT, 0), catch(SIGQUIT, 0), catch(SIGTTOU, 1), catch(SIGWINCH, 1), catch(SIGHUP, 0), catch(SIGCONT, 1);
        write(slave, "ready\n", 6);
        show("interrupted", b, read(slave, b, 9)), printf("INT %d\n", got[SIGINT]);
        write(slave, "ready\n", 6);
        show("again", b, read(slave, b, 9)), printf("QUIT %d\n", got[SIGQUIT]);
        int job = fork();
        if (!job) { setpgid(0, 0); signal(SIGTTOU, SIG_DFL), signal(SIGINT, SIG_DFL); show("job reads", b, read(slave, b, 9)); struct termios t = plain; say("job sets", tcsetattr(slave, TCSANOW, &t)); pause(); }
        setpgid(job, job);
        waitpid(job, &status, WUNTRACED), printf("job stopped by %d\n", WIFSTOPPED(status) ? WSTOPSIG(status) : -1);
        say("to the front", tcsetpgrp(slave, job)), kill(-job, SIGCONT);
        printf("front is the job: %d\n", tcgetpgrp(slave) == job);
        write(slave, "ready\n", 6);
        waitpid(job, &status, 0), printf("job ended by %d\n", WTERMSIG(status));
        signal(SIGTTOU, SIG_IGN), say("back to the front", tcsetpgrp(slave, getpid()));
        say("a group that isn't there", tcsetpgrp(slave, 9999));
        int ignores = fork();
        if (!ignores) { setpgid(0, 0), signal(SIGTTIN, SIG_IGN), show("one that can't stop", b, read(slave, b, 9)); struct termios t = plain; t.c_lflag |= TOSTOP; tcsetattr(slave, TCSANOW, &t); say("writes", write(slave, "w", 1)); _exit(0); }
        waitpid(ignores, 0, 0);
        w.ws_row = 24, w.ws_col = 80, ioctl(slave, TIOCSWINSZ, &w), ioctl(slave, TIOCSWINSZ, &w), printf("WINCH %d\n", got[SIGWINCH]);
        write(slave, "ready\n", 6);
        show("hung up", b, read(slave, b, 9)), printf("HUP %d\n", got[SIGHUP]);
        show("read after", b, read(slave, b, 9)), say("write after", write(slave, "x", 1)), polls("after", slave);
        settings("settings after", slave), say("open after", open(name, O_RDWR)), say("/dev/tty after", open("/dev/tty", O_RDWR));
        _exit(7);
    }
    const char *keys[] = {"\003", "\034", "text\n\003", 0};
    for (int i = 0; ; i++) {
        long all = 0, r;
        while (!memmem(b, all, "ready", 5) && (r = read(master, b + all, sizeof b - all)) > 0) all += r;
        usleep(30000);
        if (!keys[i]) break;
        if (i == 2) { write(master, keys[i], 5), usleep(100000), write(master, keys[i] + 5, 1); } else write(master, keys[i], strlen(keys[i]));
    }
    close(slave), close(master);
    waitpid(pid, &status, 0), printf("ended %d\n", WEXITSTATUS(status));
    say("its name is gone", access(name, F_OK));

    // The other side goes first.
    pair(), write(slave, "last", 4), close(slave), polls("left", master);
    show("still there", b, read(master, b, 9)), show("then", b, read(master, b, 9)), polls("then", master);
    slave = open(name, O_RDWR | O_NOCTTY), polls("back", master), write(slave, "x", 1), show("back", b, read(master, b, 9));
    // As much as fits.
    fcntl(slave, F_SETFL, O_RDWR | O_NONBLOCK), memset(b, 'y', 4096);
    long all = 0, r; for (int i = 0; i < 5; i++) { while ((r = write(slave, b, 4096)) > 0) all += r; usleep(20000); }
    printf("full after a while: %d, %s\n", all >= 4000, strerror(errno)), polls("full", slave);
    for (long left = all; left > 0; left -= r) if ((r = read(master, b, sizeof b)) <= 0) break;
    polls("empty", slave);
    int p[2]; pipe(p), say("a pipe is none", tcgetattr(p[0], &plain));
    for (int i = 0; i < 40; i++) { pair(); if (slave < 0) break; close(slave), close(master); }
    say("many", slave > 0);
    puts("done"), tcdrain(1);
    return 0;
}
