// Checks the flag patch: well-formed IPS records with the chosen letters, and reads it back.
// With an argument ("EC"), writes that patch to stdout instead.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../source/bandera.h"

int main(int argc, char **argv) {
    unsigned char ips[FLAG_IPS_SIZE + 1];
    ips[FLAG_IPS_SIZE] = 0xAA; // never written past the end
    if (argc > 1) {
        flag_ips(argv[1], ips);
        for (int i = 0; i < FLAG_IPS_SIZE; i++)
            printf("%02x", ips[i]);
        return 0;
    }
    assert(N_COUNTRIES == 110);
    for (int i = 0; i < N_COUNTRIES; i++) {
        const char *c = COUNTRIES[i].code;
        assert(strlen(c) == 2 && c[0] >= 'A' && c[0] <= 'Z' && c[1] >= 'A' && c[1] <= 'Z');
        flag_ips(c, ips);
        assert(ips[FLAG_IPS_SIZE] == 0xAA && flag_country(ips, FLAG_IPS_SIZE) == i);
    }
    size_t at = 5;
    int records = 0;
    assert(memcmp(ips, "PATCH", 5) == 0);
    while (memcmp(ips + at, "EOF", 3) != 0) {
        at += 5 + (ips[at + 3] << 8 | ips[at + 4]);
        records++;
        assert(at <= FLAG_IPS_SIZE - 3);
    }
    assert(records == 7 && at == FLAG_IPS_SIZE - 3);
    ips[12] ^= 1;
    assert(flag_country(ips, FLAG_IPS_SIZE) == -1 && flag_country(ips, 3) == -1);
    puts("test_bandera: OK");
    return 0;
}
