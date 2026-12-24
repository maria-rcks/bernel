// What no program may be able to do: stop the kernel, or keep a processor to itself. Each of these did once. Most are
// races, so they run for a while and side by side, and the last line is the answer: the kernel is still there.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysinfo.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#define SECONDS 4
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static double until;
static int going(void) { return now() < until; }
static void many(int n, void *(*f)(void *)) { pthread_t t; while (n--) pthread_create(&t, 0, f, 0); }
static struct sockaddr_in here(int port) { return (struct sockaddr_in){.sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)}; }
static int serve(int port) { int s = socket(AF_INET, SOCK_STREAM, 0), one = 1; struct sockaddr_in a = here(port); setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, 4); if (bind(s, (void *)&a, sizeof a) || listen(s, 1000)) perror("listen"); return s; }

// ---- numbers a program gives
static void no_stack(void) { __asm__ volatile("xor %%esp, %%esp\n mov $15, %%eax\n syscall\n hlt" ::: "memory"); }
static void bad_signal(void) { long r = syscall(SYS_rt_sigqueueinfo, getpid(), 0, -1L); printf("signal told from nowhere: %s\n", r ? strerror(errno) : "fine"); r = syscall(SYS_rt_tgsigqueueinfo, getpid(), getpid(), 0, -1L); printf("the same to a thread: %s\n", r ? strerror(errno) : "fine"); }
// A program whose interpreter wants to lie at the end of all addresses.
static void high_loader(void) {
    struct { Elf64_Ehdr h; Elf64_Phdr p[2]; char name[16]; } e = {0};
    memcpy(e.h.e_ident, "\177ELF\2\1\1", 7), e.h.e_type = ET_DYN, e.h.e_machine = EM_X86_64, e.h.e_version = 1, e.h.e_phoff = sizeof e.h, e.h.e_ehsize = sizeof e.h, e.h.e_phentsize = sizeof *e.p, e.h.e_phnum = 1;
    e.p[0] = (Elf64_Phdr){.p_type = PT_LOAD, .p_flags = 5, .p_vaddr = 0x7fffffff0000, .p_filesz = 4096, .p_memsz = 4096, .p_align = 4096};
    int d = open("/tmp/loader", O_CREAT | O_WRONLY, 0755); write(d, &e, sizeof e), ftruncate(d, 4096), close(d);
    e.h.e_phnum = 2, strcpy(e.name, "/tmp/loader");
    e.p[0].p_vaddr = 0, e.p[1] = (Elf64_Phdr){.p_type = PT_INTERP, .p_offset = (char *)e.name - (char *)&e, .p_filesz = 12, .p_memsz = 12};
    d = open("/tmp/loaded", O_CREAT | O_WRONLY, 0755); write(d, &e, sizeof e), ftruncate(d, 4096), close(d);
    execl("/tmp/loaded", "loaded", (char *)0); _exit(1);
}

// ---- numbers that change while somebody looks
static int sock, term[2], ends[2];
static void *looks(void *a) { struct pollfd p = {sock, POLLIN}; int n; while (going()) poll(&p, 1, 0), ioctl(sock, FIONREAD, &n); return 0; }
static void again(void) { int l = serve(7001), s; sock = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in a = here(7001); struct sockaddr no = {AF_UNSPEC}; many(3, looks); while (going()) { connect(sock, (void *)&a, sizeof a); if ((s = accept(l, 0, 0)) >= 0) close(s); connect(sock, &no, sizeof no); } }
static void *watches(void *a) { struct pollfd p[2] = {{term[1], POLLIN | POLLOUT}, {term[0], POLLIN | POLLOUT}}; int n; while (going()) poll(p, 2, 0), ioctl(term[0], FIONREAD, &n); return 0; }
static void typed(void) {
    int no = 0, n; char name[40]; term[0] = open("/dev/pts/ptmx", O_RDWR | O_NOCTTY); if (term[0] < 0 || ioctl(term[0], TIOCSPTLCK, &no) || ioctl(term[0], TIOCGPTN, &n)) { perror("terminal"); return; }
    sprintf(name, "/dev/pts/%d", n), term[1] = open(name, O_RDWR | O_NOCTTY); many(3, watches);
    while (going()) write(term[0], "abc\n", 4), tcflush(term[1], TCIFLUSH), write(term[1], "def", 3), tcflush(term[1], TCOFLUSH);
}
static void *through(void *a) { char b[64]; while (going()) if (a) write(ends[1], b, sizeof b); else read(ends[0], b, sizeof b); return 0; }
static void piped(void) { pipe2(ends, O_NONBLOCK); pthread_t t; pthread_create(&t, 0, through, 0), pthread_create(&t, 0, through, ends); struct pollfd p[2] = {{ends[0], POLLIN}, {ends[1], POLLOUT}}; while (going()) poll(p, 2, 0); }
static void forks(void) { while (going()) { int p = fork(); if (!p) _exit(0); waitpid(p, 0, 0); } }
static void counts(void) { struct sysinfo s; char b[200]; while (going()) { sysinfo(&s); int d = open("/proc/loadavg", O_RDONLY); read(d, b, sizeof b), close(d); d = open("/proc/sys/fs/file-nr", O_RDONLY); read(d, b, sizeof b), close(d); } }
static void *sends(void *a) { struct sockaddr_in to = here(9); to.sin_addr.s_addr = inet_addr("192.168.77.1"); int s = socket(AF_INET, SOCK_DGRAM, 0); while (going()) sendto(s, "x", 1, MSG_DONTWAIT, (void *)&to, sizeof to); return 0; }
static void ways(void) {
    int s = socket(AF_NETLINK, SOCK_RAW, 0); char got[4096]; many(2, sends);
    struct { struct nlmsghdr h; struct rtmsg r; struct rtattr a; unsigned to; struct rtattr b; int link; } q = {.r = {.rtm_family = AF_INET, .rtm_dst_len = 24, .rtm_table = RT_TABLE_MAIN, .rtm_protocol = RTPROT_STATIC, .rtm_scope = RT_SCOPE_LINK, .rtm_type = RTN_UNICAST}, .a = {8, RTA_DST}, .to = inet_addr("192.168.77.0"), .b = {8, RTA_OIF}, .link = 1};
    q.h.nlmsg_len = sizeof q;
    for (int i = 0; going(); i++) q.h.nlmsg_type = i % 2 ? RTM_DELROUTE : RTM_NEWROUTE, q.h.nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK | (i % 2 ? 0 : NLM_F_CREATE), send(s, &q, sizeof q, 0), recv(s, got, sizeof got, 0);
}

// ---- lists that get long: connections that ended, each processor with some of its own
// Linux keeps 4096 of them here.
#define EACH 6000
static void ended(int cpu) {
    cpu_set_t c; CPU_ZERO(&c); CPU_SET(cpu, &c); sched_setaffinity(0, sizeof c, &c);
    int l = serve(7100 + cpu); struct sockaddr_in a = here(7100 + cpu);
    for (int i = 0; i < EACH; i++) { int s = socket(AF_INET, SOCK_STREAM, 0); if (connect(s, (void *)&a, sizeof a)) { perror("connect"); break; } int t = accept(l, 0, 0); close(s), close(t); }
}
static long lines(const char *path, double *took) { static char b[1 << 16]; double t = now(); int d = open(path, O_RDONLY); long n = 0, r; while ((r = read(d, b, sizeof b)) > 0) for (long i = 0; i < r; i++) n += b[i] == '\n'; close(d), *took = now() - t; return n; }

// With a number only that one runs, to see which it is.
static int only = -1;
static int asked(int i) { return only < 0 || only == i; }
int main(int argc, char **argv) {
    if (argc > 1) only = atoi(argv[1]);
    mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0), mkdir("/tmp", 0777), mkdir("/dev", 0755), mkdir("/dev/pts", 0755), mount("pts", "/dev/pts", "devpts", 0, "ptmxmode=666");
    struct { char name[16]; short flags, rest[11]; } up = {"lo", 1}; ioctl(socket(AF_INET, SOCK_DGRAM, 0), 0x8914, &up);
    setvbuf(stdout, 0, _IOLBF, 0); int st;
    if (asked(0)) { if (!fork()) no_stack(); wait(&st); printf("back from a signal without a stack: %s\n", WIFSIGNALED(st) ? strsignal(WTERMSIG(st)) : "goes on"); }
    if (asked(1)) bad_signal();
    if (asked(2)) { if (!fork()) high_loader(); wait(&st); printf("a loader at the end of all addresses: %s\n", WIFSIGNALED(st) || WEXITSTATUS(st) ? "doesn't run" : "runs"); }
    if (asked(3)) {
    int cpus = sysconf(_SC_NPROCESSORS_ONLN); double took[3];
    for (int i = 0; i < cpus; i++) if (!fork()) ended(i), _exit(0);
    while (wait(&st) > 0);
    lines("/proc/net/sockstat", took); long n = lines("/proc/net/tcp", took + 1);
    printf("many connections that ended: %s, told %s\n", n > 4000 ? "thousands" : "too few", took[0] < 0.2 && took[1] < 1 ? "soon" : "late"); if (n <= 4000 || took[0] >= 0.2 || took[1] >= 1) printf("  after %.3f s and %.3f s, %ld lines\n", took[0], took[1], n);
    }
    void (*all[])(void) = {again, typed, piped, counts, forks, forks, forks, ways};
    until = now() + SECONDS;
    for (int i = 0; i < sizeof all / sizeof *all; i++) if (asked(4 + i) && !fork()) all[i](), _exit(0);
    while (wait(&st) > 0) if (st) printf("one ended with %x\n", st);
    puts("the kernel is still there"), tcdrain(1);
    return 0;
}
