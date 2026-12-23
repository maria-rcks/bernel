// Calls that must not say yes without doing the work, and things that must be given back. Prints the same on Linux.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static void say(const char *what, long r) { printf("%s: %ld %s\n", what, r < 0 ? -1 : r, r < 0 ? strerror(errno) : ""); }
static long restart(long a, long b, long c) { return syscall(SYS_reboot, a, b, c, 0); }
static pthread_mutex_t *lock;
static void *dies(void *a) { pthread_mutex_lock(lock); if (a) usleep(50000); return 0; }
static char big[70000];
int main(void) {
    setvbuf(stdout, 0, _IOLBF, 0);
    // Stopping the machine takes two numbers nobody passes by accident.
    say("stop with nothing", restart(0, 0, 0)), say("half a word", restart(0xfee1dead, 0, 0x4321fedc)), say("the other half", restart(0, 0x28121969, 0x4321fedc)), say("a strange wish", restart(0xfee1dead, 0x28121969, 5)), say("the keys", restart(0xfee1dead, 0x28121969, 0));
    // Random bytes: all that were asked for, and all different.
    say("random", getrandom(big, sizeof big, 0)); int zeros = 0; for (int i = 0; i < sizeof big; i++) zeros += !big[i]; printf("looks random: %d\n", zeros > 100 && zeros < 500);
    say("small", getrandom(big, 3, GRND_NONBLOCK)), say("none", getrandom(big, 0, 0)), say("strange", getrandom(big, 9, 99)), say("nowhere", getrandom((void *)8, 9, 0));
    // A lock whose owner died.
    lock = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    pthread_mutexattr_t at; pthread_mutexattr_init(&at), pthread_mutexattr_setrobust(&at, PTHREAD_MUTEX_ROBUST), pthread_mutexattr_setpshared(&at, PTHREAD_PROCESS_SHARED), pthread_mutex_init(lock, &at);
    pthread_t t; pthread_create(&t, 0, dies, 0), pthread_join(t, 0);
    printf("the owner died: %d\n", pthread_mutex_lock(lock) == EOWNERDEAD), printf("mended %d %d\n", pthread_mutex_consistent(lock), pthread_mutex_unlock(lock));
    pthread_create(&t, 0, dies, "slowly"), usleep(10000); printf("waited for it: %d\n", pthread_mutex_lock(lock) == EOWNERDEAD), pthread_mutex_consistent(lock), pthread_mutex_unlock(lock), pthread_join(t, 0);
    int pid = fork(); if (!pid) { pthread_mutex_lock(lock), kill(getpid(), SIGKILL); } waitpid(pid, 0, 0);
    printf("a killed process: %d\n", pthread_mutex_lock(lock) == EOWNERDEAD), pthread_mutex_consistent(lock), pthread_mutex_unlock(lock);
    void *list = 0; size_t len = 0; say("list", syscall(SYS_get_robust_list, 0, &list, &len)), printf("%d %zu\n", list != 0, len), say("wrong size", syscall(SYS_set_robust_list, big, 23)), say("nobody's", syscall(SYS_get_robust_list, 31999, &list, &len));
    memset(big, 0x41, 64); pid = fork(); if (!pid) { syscall(SYS_set_robust_list, 8, 24); _exit(3); } int s; waitpid(pid, &s, 0); printf("a list that isn't there: %d\n", WEXITSTATUS(s));
    pid = fork(); if (!pid) { syscall(SYS_set_robust_list, big, 24); _exit(4); } waitpid(pid, &s, 0); printf("a list of nonsense: %d\n", WEXITSTATUS(s));
    // msync that begins in a hole, or has one in the middle, must not keep the file.
    char *m = mmap(0, 1 << 22, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); munmap(m, 1 << 22); long bad = 0, held = 0;
    for (int i = 0; i < 1500; i++) {
        int f = open("/keeps", O_RDWR | O_CREAT | O_TRUNC, 0600); if (f < 0 || ftruncate(f, 1 << 20)) { held = i; break; }
        char *a = mmap(m + 4096, 1 << 20, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, f, 0); if (a == MAP_FAILED) { held = i; break; }
        for (int k = 0; k < 1 << 20; k += 4096) a[k] = 1;
        bad += msync(m, 8192, MS_SYNC) != -1 || errno != ENOMEM; munmap(a + 4096, 4096), bad += msync(m + 4096, 1 << 20, MS_SYNC) != -1 || errno != ENOMEM;
        munmap(a, 1 << 20), close(f), unlink("/keeps");
    }
    printf("1500 files of 1 MiB: wrong %ld, stopped at %ld\n", bad, held);
    // Processor time runs while working, not while sleeping.
    struct timespec c0, c1; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &c0), usleep(200000), clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &c1); printf("asleep: %d\n", (c1.tv_sec - c0.tv_sec) * 1000 + (c1.tv_nsec - c0.tv_nsec) / 1000000 < 50);
    puts("done"), tcdrain(1);
    return 0;
}
