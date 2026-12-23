#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
int main(int argc, char **argv) {
    char *p = malloc(100000);
    snprintf(p, 100000, "hello from %s, %d argument, pi is %.4f", argv[0], argc, 3.14159);
    puts(p);
    free(p);
    // Linux drops what the serial port still holds when its first program ends.
    fflush(stdout);
    tcdrain(1);
    return 0;
}
