// What a program learns about the network and changes there: netlink, getifaddrs and packet sockets. As on Linux.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <ifaddrs.h>
#include <linux/if_link.h>
#include <linux/if_packet.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
static void say(const char *what, long r) { if (r < 0) printf("%s: %ld %s\n", what, r, strerror(errno)); else printf("%s: %ld \n", what, r); }
static int s; static unsigned number; static char buf[65536];
static struct { struct nlmsghdr h; char body[1000]; } q;
static void begin(int type, int flags, const void *part, int n) { memset(&q, 0, sizeof q); q.h.nlmsg_type = type, q.h.nlmsg_flags = NLM_F_REQUEST | flags, q.h.nlmsg_seq = ++number, memcpy(NLMSG_DATA(&q.h), part, n), q.h.nlmsg_len = NLMSG_LENGTH(n); }
static void add(int type, const void *p, int n) { struct rtattr *a = (void *)((char *)&q + NLMSG_ALIGN(q.h.nlmsg_len)); a->rta_type = type, a->rta_len = RTA_LENGTH(n), memcpy(RTA_DATA(a), p, n), q.h.nlmsg_len = NLMSG_ALIGN(q.h.nlmsg_len) + RTA_LENGTH(n); }
static const char *address(int family, const void *p) { static char t[4][60]; static int k; k = (k + 1) & 3; return inet_ntop(family, p, t[k], 60); }
static void one(struct nlmsghdr *h) {
    void *b = NLMSG_DATA(h); struct rtattr *a; int n;
    if (h->nlmsg_type == NLMSG_ERROR) { struct nlmsgerr *e = b; printf("  answer: %s\n", e->error ? strerror(-e->error) : "done"); return; }
    if (h->nlmsg_type == NLMSG_DONE) { puts("  the end"); return; }
    if (h->nlmsg_type == RTM_NEWLINK) { struct ifinfomsg *i = b; printf("  link %d kind %d flags %x", i->ifi_index, i->ifi_type, i->ifi_flags); for (a = IFLA_RTA(i), n = IFLA_PAYLOAD(h); RTA_OK(a, n); a = RTA_NEXT(a, n)) if (a->rta_type == IFLA_IFNAME) printf(" name %s", (char *)RTA_DATA(a)); else if (a->rta_type == IFLA_MTU) printf(" mtu %d", *(int *)RTA_DATA(a)); else if (a->rta_type == IFLA_ADDRESS) printf(" card %d bytes", (int)RTA_PAYLOAD(a)); else if (a->rta_type == IFLA_STATS64) printf(" counts"); puts(""); }
    if (h->nlmsg_type == RTM_NEWADDR) { struct ifaddrmsg *i = b; printf("  address on %d, bits %d scope %d", i->ifa_index, i->ifa_prefixlen, i->ifa_scope); for (a = IFA_RTA(i), n = IFA_PAYLOAD(h); RTA_OK(a, n); a = RTA_NEXT(a, n)) if (a->rta_type == IFA_ADDRESS) printf(" is %s", address(i->ifa_family, RTA_DATA(a))); else if (a->rta_type == IFA_LOCAL) printf(" own %s", address(i->ifa_family, RTA_DATA(a))); else if (a->rta_type == IFA_LABEL) printf(" on %s", (char *)RTA_DATA(a)); puts(""); }
    if (h->nlmsg_type == RTM_NEWROUTE) { struct rtmsg *r = b; if (r->rtm_table != RT_TABLE_MAIN) return; printf("  route bits %d", r->rtm_dst_len); for (a = RTM_RTA(r), n = RTM_PAYLOAD(h); RTA_OK(a, n); a = RTA_NEXT(a, n)) if (a->rta_type == RTA_DST) printf(" to %s", address(r->rtm_family, RTA_DATA(a))); else if (a->rta_type == RTA_OIF) printf(" over %d", *(int *)RTA_DATA(a)); puts(""); }
}
static void go(const char *what) {
    printf("%s:\n", what); struct sockaddr_nl k = {AF_NETLINK}; if (sendto(s, &q, q.h.nlmsg_len, 0, (void *)&k, sizeof k) < 0) { say("  send", -1); return; }
    for (;;) { struct pollfd p = {s, POLLIN}; if (poll(&p, 1, 300) != 1) return; struct sockaddr_nl f; socklen_t l = sizeof f; int n = recvfrom(s, buf, sizeof buf, 0, (void *)&f, &l); if (n < 0) { say("  read", n); return; } if (f.nl_pid || l != sizeof f) puts("  from a stranger"); int more = 0; for (struct nlmsghdr *h = (void *)buf; NLMSG_OK(h, n); h = NLMSG_NEXT(h, n)) { if (h->nlmsg_seq != number) puts("  a wrong number"); one(h), more = h->nlmsg_flags & NLM_F_MULTI && h->nlmsg_type != NLMSG_DONE; } if (!more) return; }
}
static void dump(const char *what, int type, int family) { struct ifinfomsg g = {family}; begin(type, NLM_F_DUMP, &g, sizeof g); go(what); }
static void add_address(const char *what, int type, int flags, const char *a, int bits, int link) { struct ifaddrmsg i = {strchr(a, ':') ? AF_INET6 : AF_INET, bits, 0, RT_SCOPE_HOST, link}; char b[16]; inet_pton(i.ifa_family, a, b), begin(type, NLM_F_ACK | flags, &i, sizeof i), add(IFA_LOCAL, b, i.ifa_family == AF_INET ? 4 : 16), add(IFA_ADDRESS, b, i.ifa_family == AF_INET ? 4 : 16), go(what); }
static void list(const char *what) { struct ifaddrs *l, *i; printf("%s:\n", what); if (getifaddrs(&l)) { say("  getifaddrs", -1); return; } for (i = l; i; i = i->ifa_next) { int f = i->ifa_addr ? i->ifa_addr->sa_family : -1; printf("  %s %x family %d", i->ifa_name, i->ifa_flags, f); if (f == AF_INET) printf(" %s mask %s", address(f, &((struct sockaddr_in *)i->ifa_addr)->sin_addr), address(f, &((struct sockaddr_in *)i->ifa_netmask)->sin_addr)); if (f == AF_INET6) printf(" %s", address(f, &((struct sockaddr_in6 *)i->ifa_addr)->sin6_addr)); puts(""); } freeifaddrs(l); }

int main(void) {
    setvbuf(stdout, 0, _IOLBF, 0); int u = socket(AF_INET, SOCK_DGRAM, 0); struct ifreq r = {0}; strcpy(r.ifr_name, "lo"), r.ifr_flags = IFF_UP | IFF_RUNNING, ioctl(u, SIOCSIFFLAGS, &r), usleep(100000);
    s = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE), say("socket", s >= 0); struct sockaddr_nl me = {AF_NETLINK}; socklen_t l = sizeof me; say("bind", bind(s, (void *)&me, sizeof me)), say("name", getsockname(s, (void *)&me, &l)), printf("%d %d numbered %d\n", me.nl_family, l, me.nl_pid != 0);
    say("no streams", socket(AF_NETLINK, SOCK_STREAM, 0)), say("no such protocol", socket(AF_NETLINK, SOCK_RAW, 99)), say("nothing yet", recv(s, buf, 9, MSG_DONTWAIT));
    dump("links", RTM_GETLINK, 0), dump("addresses", RTM_GETADDR, 0), dump("of 4", RTM_GETADDR, AF_INET), dump("of 6", RTM_GETADDR, AF_INET6); struct ifinfomsg i = {0}; i.ifi_index = 1, begin(RTM_GETLINK, 0, &i, sizeof i), go("one link"), i.ifi_index = 0, begin(RTM_GETLINK, 0, &i, sizeof i), add(IFLA_IFNAME, "lo", 3), go("by name"), begin(RTM_GETLINK, 0, &i, sizeof i), add(IFLA_IFNAME, "nope", 5), go("none of that name"), i.ifi_index = 77, begin(RTM_GETLINK, 0, &i, sizeof i), go("none of that number");
    list("as the library sees it");
    add_address("another address", RTM_NEWADDR, NLM_F_CREATE | NLM_F_EXCL, "127.5.5.5", 32, 1), add_address("again", RTM_NEWADDR, NLM_F_CREATE | NLM_F_EXCL, "127.5.5.5", 32, 1), add_address("no such link", RTM_NEWADDR, NLM_F_CREATE, "127.5.5.6", 32, 9), add_address("too many bits", RTM_NEWADDR, NLM_F_CREATE, "127.5.5.6", 33, 1), dump("now", RTM_GETADDR, AF_INET), add_address("away", RTM_DELADDR, 0, "127.5.5.5", 32, 1), add_address("twice", RTM_DELADDR, 0, "127.5.5.5", 32, 1), dump("as before", RTM_GETADDR, AF_INET);
    i = (struct ifinfomsg){.ifi_index = 1}; int mtu = 9000; begin(RTM_NEWLINK, NLM_F_ACK, &i, sizeof i), add(IFLA_MTU, &mtu, 4), go("another mtu"), strcpy(r.ifr_name, "lo"), ioctl(u, SIOCGIFMTU, &r), printf("%d\n", r.ifr_mtu), mtu = 65536, begin(RTM_NEWLINK, NLM_F_ACK, &i, sizeof i), add(IFLA_MTU, &mtu, 4), go("back");
    // peeking at how long an answer is, as programs do, and one that is cut off
    begin(RTM_GETADDR, NLM_F_DUMP, &(struct ifaddrmsg){AF_INET}, sizeof(struct ifaddrmsg)), send(s, &q, q.h.nlmsg_len, 0); int whole = recv(s, 0, 0, MSG_PEEK | MSG_TRUNC); say("peeked", whole > 0), say("the same", recv(s, buf, sizeof buf, 0) == whole); while (recv(s, buf, sizeof buf, MSG_DONTWAIT) > 0);
    begin(RTM_GETLINK, NLM_F_ACK, &i, sizeof i), q.h.nlmsg_len = 5, say("too short", sendto(s, &q, 40, 0, 0, 0)), say("no answer", recv(s, buf, 99, MSG_DONTWAIT)), close(s);
    // packet sockets
    int p = socket(AF_PACKET, SOCK_DGRAM, htons(0x800)); say("packets", p >= 0); struct sockaddr_ll a = {AF_PACKET, htons(0x800), 1}; say("bind", bind(p, (void *)&a, sizeof a)), l = sizeof a, memset(&a, 0, sizeof a), say("name", getsockname(p, (void *)&a, &l)), printf("%d %x %d kind %d, %d bytes of card\n", a.sll_family, ntohs(a.sll_protocol), a.sll_ifindex, a.sll_hatype, a.sll_halen), a.sll_ifindex = 55, say("no such link", bind(p, (void *)&a, sizeof a)), say("no other side", getpeername(p, (void *)&a, &l)), close(p);
    if (!fork()) { setuid(5), say("not for everyone", socket(AF_PACKET, SOCK_RAW, htons(3))), s = socket(AF_NETLINK, SOCK_RAW, 0), add_address("nor this", RTM_NEWADDR, NLM_F_CREATE, "127.6.6.6", 32, 1), list("but looking is"), fflush(stdout), _exit(0); } wait(0);
    errno = 0, say("priority", getpriority(PRIO_PROCESS, 0)), say("of nobody", getpriority(PRIO_PROCESS, 30000)), say("nonsense", getpriority(9, 0)), say("lower", setpriority(PRIO_PROCESS, 0, 5)), say("now", getpriority(PRIO_PROCESS, 0)), say("far too low", setpriority(PRIO_PROCESS, 0, 99)), say("so", getpriority(PRIO_PROCESS, 0)); if (!fork()) { say("inherited", getpriority(PRIO_PROCESS, 0)), setuid(5), say("not up again", setpriority(PRIO_PROCESS, 0, 0)), fflush(stdout), _exit(0); } wait(0);
    tcdrain(1); return 0;
}
