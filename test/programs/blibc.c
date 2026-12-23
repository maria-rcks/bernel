// The first program on bernel's own C library: allocates, formats, prints, and uses a thread-local variable.
#include <stdio.h>
#include <stdlib.h>
static __thread int here = 41;
int main(int argc, char **argv) {
    char *p = malloc(1000);
    here += argc;
    snprintf(p, 1000, "hello from %s, %d argument, %d", argv[0], argc, here);
    puts(p);
    free(p);
    return 0;
}
