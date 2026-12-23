// How much memory is free, in KiB. What a kernel calls the total leaves out what it took for itself first.
#include <stdio.h>
#include <sys/sysinfo.h>
int main(void) {
    struct sysinfo s;
    if (sysinfo(&s)) { puts("no sysinfo"); return 1; }
    printf("memory-free-kb %lu\n", s.freeram * s.mem_unit / 1024);
    return 0;
}
