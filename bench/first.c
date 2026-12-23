// The first program: says so with one write and stops the machine.
#include <sys/syscall.h>
#include <unistd.h>
int main(void) {
    write(1, "FIRST-MARK LAST-MARK\n", 21);
    usleep(20000);
    syscall(SYS_reboot, 0xfee1dead, 0x28121969, 0x4321fedc, 0);
    return 0;
}
