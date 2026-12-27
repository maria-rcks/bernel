// Run alone on one processor so sysinfo can count exactly what each hole gives back.
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/sysinfo.h>

#define CHECK(x) do { if (!(x)) { printf("frames: line %d, round %d: %s\n", __LINE__, round_no, #x); exit(1); } } while (0)
enum { BATCH = 32, STRIDE = BATCH + 3, ROUNDS = 2 * BATCH + 3, WORDS = 1024 };
typedef uint32_t page[WORDS];
static int round_no;

static unsigned long available(void) {
    struct sysinfo s;
    CHECK(!sysinfo(&s));
    return s.freeram * s.mem_unit;
}

// Check the entire page, including the words that held free frame addresses.
static void fill(page *p, unsigned mark) {
    for (int i = 0; i < WORDS; i++) {
        CHECK(!(*p)[i]);
        (*p)[i] = mark;
    }
}

int main(void) {
    int flags = MAP_PRIVATE | MAP_ANONYMOUS, rw = PROT_READ | PROT_WRITE;
    size_t bytes = ROUNDS * STRIDE * sizeof(page);
    page *p = mmap(NULL, bytes, rw, flags, -1, 0);
    CHECK(p != MAP_FAILED);
    for (round_no = 0; round_no < ROUNDS; round_no++) {
        // Keep earlier pages live. An odd stride sweeps the positions in a fresh
        // batch instead of returning a frame at the same point each time.
        int start = round_no * STRIDE;
        for (int j = 0; j < STRIDE; j++) fill(p + start + j, start + j + 1);
        // Leave a live page on either side, even for the last holes of 31, 32 and 33.
        int count = round_no < 2 * BATCH ? 1 : BATCH - 1 + (round_no - 2 * BATCH);
        size_t len = count * sizeof(page);
        page *hole = p + start + 1;
        unsigned long before = available();
        CHECK(!munmap(hole, len));
        CHECK(available() == before + len);
        CHECK(mmap(hole, len, rw, flags | MAP_FIXED_NOREPLACE, -1, 0) == hole);
        CHECK(available() == before + len);
        for (int j = 0; j < count; j++) fill(hole + j, start + j + 2);
        CHECK(available() == before);
    }
    // Any duplicate allocation can overwrite an earlier page, even across rounds.
    for (unsigned j = 0; j < ROUNDS * STRIDE; j++)
        for (int i = 0; i < WORDS; i++) CHECK(p[j][i] == j + 1);
    CHECK(!munmap(p, bytes));
    puts("frame batches passed");
    return 0;
}
