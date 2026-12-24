// Checks the Online Deluxe swap on a made-up plugin: every place or nothing, and back again.
// With two file names it adapts a real one, to compare with others.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "../source/deluxe.h"
#include "../source/preterna.h"

static const unsigned char NEXTENDO[4] = {DELUXE_NEXTENDO}, LANTERNA[4] = {DELUXE_LANTERNA};

static void load(unsigned char *p, unsigned reg, unsigned gap) { // 3.135.232.168
    put_le32(p, 0x5290E060u | reg);
    put_le32(p + 4 + gap, 0x72B51D00u | reg);
}

int main(int argc, char **argv) {
    char ip[16];
    snprintf(ip, sizeof ip, "%d.%d.%d.%d", LANTERNA[0], LANTERNA[1], LANTERNA[2], LANTERNA[3]);
    assert(strcmp(ip, SERVER_IP) == 0);
    if (argc == 3) {
        static unsigned char d[1 << 20];
        FILE *f = fopen(argv[1], "rb");
        size_t n = f ? fread(d, 1, sizeof d, f) : 0;
        unsigned char *before = malloc(sizeof d);
        memcpy(before, d, sizeof d);
        assert(deluxe_swap(d, n, NEXTENDO, LANTERNA));
        fwrite(d, 1, n, fopen(argv[2], "wb"));
        assert(!deluxe_swap(d, n, NEXTENDO, LANTERNA));
        assert(deluxe_swap(d, n, LANTERNA, NEXTENDO) && memcmp(before, d, n) == 0);
        return 0;
    }
    unsigned char nro[0x200] = {0}, before[sizeof nro];
    memcpy(nro + 0x10, "NRO0", 4);
    put_le32(nro + 0x24, 0x180);
    load(nro + 0x80, 8, 0);
    load(nro + 0xA0, 9, 8); // the compiler may put other instructions in between
    load(nro + 0x1A0, 8, 0); // past the code: data, never touched
    load(nro + 0x17C - 4, 10, 0); // the very last instruction
    memcpy(before, nro, sizeof nro);
    assert(!deluxe_swap(nro, 0x100, NEXTENDO, LANTERNA)); // cut short
    assert(deluxe_swap(nro, sizeof nro, NEXTENDO, LANTERNA));
    assert(le32(nro + 0x80) == 0x52938728u && le32(nro + 0x84) == 0x72AA6868u);
    assert(memcmp(nro + 0x180, before + 0x180, 0x80) == 0);
    assert(deluxe_swap(nro, sizeof nro, LANTERNA, NEXTENDO));
    assert(memcmp(before, nro, sizeof nro) == 0);
    load(nro + 0xC0, 3, 28); // one place is written another way: nothing at all
    memcpy(before, nro, sizeof nro);
    assert(!deluxe_swap(nro, sizeof nro, NEXTENDO, LANTERNA));
    assert(memcmp(before, nro, sizeof nro) == 0);
    memset(nro + 0x80, 0, 0x100);
    assert(!deluxe_swap(nro, sizeof nro, NEXTENDO, LANTERNA)); // no place
    nro[0x10] = 'X';
    assert(!deluxe_swap(nro, sizeof nro, NEXTENDO, LANTERNA));
    puts("test_deluxe: OK");
    return 0;
}
