#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    char *p = malloc(100000);
    snprintf(p, 100000, "hello from %s, %d argument, pi is %.4f", argv[0], argc, 3.14159);
    puts(p);
    free(p);
    return 0;
}
