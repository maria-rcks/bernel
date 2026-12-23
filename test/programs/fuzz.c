// Random system calls with arguments chosen to hurt. The kernel must survive; this program may well not.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#ifndef AF_PACKET
#define AF_PACKET 17
#endif
#ifndef AF_NETLINK
#define AF_NETLINK 16
#endif
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
static unsigned long s;
static unsigned long draw(void) {
    unsigned long n = (s += 0x9e3779b97f4a7c15ul);
    n = (n ^ (n >> 30)) * 0xbf58476d1ce4e5b9ul;
    n = (n ^ (n >> 27)) * 0x94d049bb133111ebul;
    return n ^ (n >> 31);
}
static char room[1 << 17];
static unsigned long pick(void) {
    unsigned long r = draw(), v = r >> 8;
    switch (r & 15) {
    case 0: return 0;
    case 1: return -(v & 0xffff);
    case 2: return 1ul << (v & 63);
    case 3: return (1ul << (v & 63)) - 1;
    case 4: return 0x7ffffffff000ul - (v & 0x2fff);
    case 5: return 0xffff800000000000ul + (v & 0xffffff);
    case 6: return (unsigned long)room + (v & 8191);
    case 7: return 0x20000000 + (v & 0xff) * 4096;
    case 8: return 0x20000000 + (v & 0xfffff);
    case 9: return (v & 0xff) * 4096;
    // Not this stack: a call that writes there would change the loop counter.
    case 10: return (unsigned long)room + (v & 0xffff);
    case 11: return draw();
    default: return v & 0x3f;
    }
}
// Files that are made while they are read, some of them of a process that may end meanwhile.
static const char *const looks[] = {
    "/proc/self/maps", "/proc/self/stat", "/proc/self/status", "/proc/self/mountinfo", "/proc/self/mounts", "/proc/self/environ", "/proc/self/cmdline", "/proc/self/fd", "/proc/self/task",
    "/proc/self/exe", "/proc/self/cwd", "/proc/self/root/proc/self/fd/3", "/proc/self/comm", "/proc/self/oom_score_adj", "/proc/thread-self/fdinfo/5", "/proc/meminfo", "/proc/cpuinfo", "/proc/stat",
    "/proc/loadavg", "/proc/sys/kernel/hostname", "/proc/sys/kernel/random/uuid", "/proc", "/proc/1/fd/0", "/proc/1/maps",
};
static char other[64];
static const char *look(void) {
    unsigned long r = draw();
    if (r & 1) return looks[(r >> 8) % (sizeof looks / sizeof *looks)];
    // The same of some other process, by its number.
    const char *rest = looks[(r >> 8) % 13] + 10; char *p = other; unsigned id = 1 + (r >> 32) % 3000, unit = 1000;
    for (const char *s = "/proc/"; *s; ) *p++ = *s++;
    while (unit > id) unit /= 10;
    for (; unit; unit /= 10) *p++ = '0' + id / unit % 10;
    while (*rest) *p++ = *rest++;
    *p = 0;
    return other;
}
static struct timespec soon = {0, 1000};
// What a terminal can be asked. FIONBIO isn't here: a terminal that waits after all would keep this program forever.
static const unsigned long asks[] = {
    0x5401, 0x5402, 0x5403, 0x5404, 0x802c542a, 0x402c542b, 0x402c542c, 0x402c542d, 0x5409, 0x540a, 0x540b, 0x540c, 0x540d, 0x540e, 0x540f,
    0x5410, 0x5411, 0x5413, 0x5414, 0x541b, 0x5422, 0x5425, 0x5429, 0x80045430, 0x40045431, 0x80045439,
};
int main(int argc, char **argv) {
    // Its own name is on the stack, where random addresses may find it. As root it could cut or remove its own file.
    for (char *p = argv[0], *end = (char *)(((unsigned long)p | 4095) - 7); p < end; p++) *p = 0;
    unsigned lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    s = (unsigned long)hi << 32 | lo;
    // Many a call may rightly wait forever. So the calls are made in a child, which gets a second.
    sigset_t child;
    sigemptyset(&child), sigaddset(&child, SIGCHLD), sigprocmask(SIG_BLOCK, &child, 0);
    int pid = fork(), status;
    // Without a child, the kill below would be for everybody.
    if (pid < 0) { dprintf(2, "fuzz: fork: error %d\n", errno); return 2; }
    if (pid) {
        struct timespec most = {1, 0};
        sigtimedwait(&child, 0, &most), kill(pid, SIGKILL);
        while (waitpid(pid, &status, 0) != pid) {}
        return WIFSIGNALED(status) && WTERMSIG(status) != SIGKILL ? 1 : 0;
    }
    sigprocmask(SIG_UNBLOCK, &child, 0);
    // One that takes all memory would only end the others.
    struct rlimit most = {256 << 20, 256 << 20}; setrlimit(RLIMIT_AS, &most);
    // A pseudoterminal to break, with both its sides, instead of the console: nobody types there, and the log is on it.
    if (access("/dev/ptmx", F_OK)) mkdir("/dev", 0755), mount("dev", "/dev", "devtmpfs", 0, 0);
    if (access("/dev/pts/ptmx", F_OK)) mount("pts", "/dev/pts", "devpts", 0, 0);
    int null = open("/dev/null", O_RDWR);
    dup2(null, 0), dup2(null, 1), dup2(null, 2);
    if (access("/proc/self", F_OK)) mkdir("/proc", 0755), mount("proc", "/proc", "proc", 0, 0);
    int zero = 0, n = 0, master = open("/dev/ptmx", O_RDWR | O_NONBLOCK | O_NOCTTY);
    char name[] = "/dev/pts/000";
    ioctl(master, TIOCSPTLCK, &zero), ioctl(master, TIOCGPTN, &n);
    if (n < 10) name[9] = '0' + n, name[10] = 0; else if (n < 100) name[9] = '0' + n / 10, name[10] = '0' + n % 10, name[11] = 0; else name[9] = '0' + n / 100, name[10] = '0' + n / 10 % 10, name[11] = '0' + n % 10;
    if (draw() & 1) setsid();
    // Some of each kind of file that is only there to wait for. None of them blocks.
    unsigned long set = 0xffff;
    int ep = syscall(SYS_epoll_create1, 0), other = syscall(SYS_epoll_create1, 0), event = syscall(SYS_eventfd2, 1, O_NONBLOCK), timer = syscall(SYS_timerfd_create, 1, O_NONBLOCK), sig = syscall(SYS_signalfd4, -1, &set, 8, O_NONBLOCK);
    int waits[] = {ep, other, event, timer, sig, master, 0};
    open(name, O_RDWR | O_NONBLOCK);
    // Sockets of every kind, joined to each other. None of them blocks.
    int socks[9], pair[2]; struct sockaddr_in here = {AF_INET, htons(1024 + getpid() % 60000), {htonl(0x7f000001)}}; socklen_t len = sizeof here;
    for (int t = 0; t < 2; t++) socketpair(AF_UNIX, (t ? SOCK_DGRAM : SOCK_STREAM) | SOCK_NONBLOCK, 0, pair), socks[t * 2] = pair[0], socks[t * 2 + 1] = pair[1];
    socks[4] = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0), bind(socks[4], (void *)&here, len), getsockname(socks[4], (void *)&here, &len), connect(socks[4], (void *)&here, len);
    here.sin_port = htons(1024 + getpid() % 60000), socks[5] = socket(AF_INET, SOCK_STREAM, 0), bind(socks[5], (void *)&here, len), listen(socks[5], 4), getsockname(socks[5], (void *)&here, &len), socks[6] = socket(AF_INET, SOCK_STREAM, 0), connect(socks[6], (void *)&here, len), socks[7] = accept4(socks[5], 0, 0, SOCK_NONBLOCK), fcntl(socks[5], F_SETFL, O_NONBLOCK), fcntl(socks[6], F_SETFL, O_NONBLOCK), socks[8] = socket(AF_INET6, SOCK_STREAM | SOCK_NONBLOCK, 0);
    static struct sockaddr_in server; server = here;
    // And those that talk about the network itself: netlink, packets as they come, raw ones.
    int net = socket(AF_NETLINK, SOCK_RAW | SOCK_NONBLOCK, 0), tap = socket(AF_PACKET, SOCK_RAW | SOCK_NONBLOCK, 0x300), ping = socket(AF_INET, SOCK_RAW | SOCK_NONBLOCK, 1);
    // Somebody watches the places it works in, and it sometimes more.
    int hears = syscall(SYS_inotify_init1, O_NONBLOCK); syscall(SYS_inotify_add_watch, hears, "/", 0xfff), syscall(SYS_inotify_add_watch, hears, "/dev", 0xfff), syscall(SYS_inotify_add_watch, hears, ".", 0xfff);
    static struct { unsigned len; unsigned short type, flags; unsigned seq, pid; unsigned char body[240]; } ask;
    int i;
    for (i = 0; i < 20000; i++) {
        long n = draw() % 340;
        // Not the ones that end this program, or fill the console.
        if (n == SYS_exit || n == SYS_exit_group) continue;
        // Nor those that may rightly wait forever.
        if (n == SYS_nanosleep || n == SYS_clock_nanosleep || n == SYS_pipe || n == SYS_pause || n == SYS_rt_sigsuspend) continue;
        // Nor make copies of this program without end: one now and then, which ends at once.
        if (n == SYS_clone || n == SYS_vfork) continue;
        if (n == SYS_fork) { if (i % 16 == 0 && !syscall(n)) syscall(SYS_exit_group, 0); continue; }
        unsigned long a = pick(), b = pick(), c = pick();
        // Mostly leave this program's own memory alone, or it dies on the first few calls.
        if ((n == SYS_munmap || n == SYS_mprotect || n == SYS_mmap) && a - 0x20000000 > 0x1000000 && draw() & 63) a = 0x20000000 + (a & 0xfffff);
        if ((n == SYS_open || n == SYS_stat || n == SYS_lstat || n == SYS_readlink || n == SYS_chdir || n == SYS_access) && draw() & 1) { long f = syscall(n, look(), n == SYS_open ? draw() & 2 : b, c); if (n == SYS_open && f >= 0) { syscall(draw() & 3 ? SYS_read : SYS_getdents64, f, room, 1 + (draw() & 0xffff)); if (draw() & 7) syscall(SYS_close, f); } continue; }
        // A terminal takes gigabytes, but not in the time there is.
        if (n == SYS_write && draw() & 255) c &= 0xffff;
        if (n == SYS_write || n == SYS_writev) a = master < 0 || draw() & 1 ? 77 : master + (draw() & 1);
        if (n == SYS_ioctl) { a = master >= 0 && draw() & 3 ? master + (draw() & 1) : a; if (draw() & 7) b = asks[draw() % (sizeof asks / sizeof *asks)]; }
        if (n == SYS_inotify_add_watch || n == SYS_inotify_rm_watch) { a = draw() & 7 ? hears : a; if (draw() & 1) { syscall(n, a, n == SYS_inotify_rm_watch ? 1 + draw() % 8 : (unsigned long)(char *[]){"/", "/dev", "/dev/null", "/proc"}[draw() % 4], draw() & 1 ? 0xfff | draw() << 24 : c); syscall(SYS_read, hears, room, draw() % 5000); continue; } }
        if (n == SYS_inotify_init || n == SYS_inotify_init1) { syscall(SYS_inotify_init1, O_NONBLOCK | (draw() & 1 ? c : 0)); continue; }
        if (n == SYS_pipe2) b |= 04000;
        if (n == SYS_sendto && !(draw() & 3)) {
            // A request that looks right at first, with small numbers and attributes of all lengths.
            ask.type = 16 + draw() % 16, ask.flags = 1 | (draw() & 1 ? 0x300 : draw() & 0x705), ask.seq++; int at = (int[]){16, 8, 12, 12}[(ask.type >> 2) & 3];
            for (int k = 0; k < at; k++) ask.body[k] = draw() & 3 ? draw() % 34 : 0; ask.body[0] = (int[]){0, 2, 10, 2}[draw() % 4], ask.body[4] = draw() % 3;
            while (at < 200 && draw() & 7) { int len = draw() & 7 ? 4 + (int[]){4, 16, 3, 0}[draw() % 4] : draw() % 60; ask.body[at] = len, ask.body[at + 1] = 0, ask.body[at + 2] = 1 + draw() % 9, ask.body[at + 3] = 0; for (int k = 4; k < 36; k++) ask.body[at + k] = draw() & 1 ? draw() : 127; at += (len + 3) & ~3; }
            ask.len = 16 + at + (draw() & 7 ? 0 : (int)(draw() % 40) - 20); syscall(n, net, &ask, 16 + (at & 255), 0, 0, 0); while (syscall(SYS_recvfrom, net, room, 1 + draw() % 4000, 0, 0, 0) > 0 && draw() & 3) {} continue;
        }
        if (n == SYS_sendmsg && !(draw() & 1)) { syscall(SYS_sendto, draw() & 1 ? ping : tap, pick(), draw() % 3000, 0, &server, 16); syscall(SYS_recvfrom, ping, room, 99, 0, 0, 0); continue; }
        if ((n >= SYS_socket && n <= SYS_getsockopt) || n == SYS_accept4 || n == SYS_recvmmsg || n == SYS_sendmmsg || (n == SYS_ioctl && !(draw() & 3))) {
            // One that waits after all would keep this program forever, and so would lingering.
            if (n == SYS_accept) n = SYS_accept4;
            if (n == SYS_socket) a = (int[]){1, 2, 10}[draw() % 3], b = 1 + draw() % 2 | SOCK_NONBLOCK, c = 0;
            else if (n == SYS_socketpair) a = 1, b |= SOCK_NONBLOCK;
            else if (draw() & 15) a = socks[draw() % 9];
            if ((n == SYS_setsockopt) && c == 13 || n == SYS_ioctl && b == 0x5421) continue;
            if ((n == SYS_setsockopt || n == SYS_getsockopt) && draw() & 3) b = (int[]){1, 0, 6, 41}[draw() % 4], c = draw() % 70, c += c == 13;
            if ((n == SYS_connect || n == SYS_bind) && draw() & 1) b = (unsigned long)&server, c = 16;
            syscall(n, a, b, c, n == SYS_accept4 ? SOCK_NONBLOCK : pick(), n == SYS_recvmmsg ? (unsigned long)&soon : pick(), pick()); continue;
        }
        if (n == SYS_wait4) c |= 1;
        // A pipe that waits after all would keep this program forever.
        if (n == SYS_fcntl && (b & 0xffffffff) == 4) continue;
        // A random handler for a signal that comes, or a random stack for it, ends this program: rarely.
        if ((n == SYS_rt_sigaction || n == SYS_sigaltstack || n == SYS_arch_prctl || n == SYS_rt_sigreturn) && draw() & 1023) b = 0, a = n == SYS_sigaltstack ? 0 : a & 63, n = n == SYS_rt_sigreturn ? SYS_getpid : n;
        if (n == SYS_epoll_ctl && draw() & 3) { static struct { unsigned e; unsigned long d; } __attribute__((packed)) ev; ev.e = draw(), a = draw() & 1 ? ep : other, b = 1 + draw() % 3, c = waits[draw() % 7]; syscall(n, a, b, c, &ev); continue; }
        if (n == SYS_epoll_wait || n == SYS_epoll_pwait) { syscall(n, draw() & 3 ? (draw() & 1 ? ep : other) : a, b, draw() & 1 ? c & 63 : c, draw() & 1, n == SYS_epoll_pwait && !(draw() & 7) ? pick() : 0, 8); continue; }
        if (n == SYS_timerfd_settime || n == SYS_timerfd_gettime) a = draw() & 3 ? timer : a;
        if (n == SYS_rt_sigtimedwait) { syscall(n, a, b, &soon, 8); continue; }
        // Its own alarm would end it.
        if (n == SYS_alarm || n == SYS_setitimer) { if (draw() & 63) continue; }
        if (n == SYS_select || n == SYS_pselect6) { static struct { long a, b; } t; t.a = 0, t.b = draw() % 1000; syscall(n, a, b, c, pick(), draw() & 15 ? (unsigned long)&t : pick(), n == SYS_pselect6 && !(draw() & 3) ? pick() : 0); continue; }
        if (n == SYS_poll) c &= 1;
        if (n == SYS_ppoll) c = (unsigned long)&soon;
        // Signals that do nothing, or don't exist.
        if (n == SYS_kill || n == SYS_tkill) b = draw() & 1 ? 0 : 17;
        if (n == SYS_tgkill) c = draw() & 1 ? 17 : 65 + (c & 0xffff);
        if (n == SYS_futex) { syscall(n, a, b, c, ((b & 127) == 0 || (b & 127) == 9) ? (unsigned long)&soon : pick(), pick(), pick()); continue; }
        if (n == SYS_mmap && (draw() & 3)) syscall(n, a, b, c, 0x22 | (draw() & 0x10), -1, 0);
        else syscall(n, a, b, c, pick(), pick(), pick());
    }
    return 0;
}
