// Checks the browser patches against the bytes of the 22.5.0 one, and that each has its own build.
#include <assert.h>
#include <stdio.h>

#include "../source/navegador.h"

int main(int argc, char **argv) {
    unsigned char ips[BROWSER_IPS_SIZE + 1];
    ips[BROWSER_IPS_SIZE] = 0xAA; // never written past the end
    if (argc > 1) { // prints them all, to compare with others
        for (size_t i = 0; i < N_BROWSER_PATCHES; i++) {
            browser_ips(BROWSER_PATCHES[i].at, ips);
            printf("%s ", BROWSER_PATCHES[i].build);
            for (int b = 0; b < BROWSER_IPS_SIZE; b++)
                printf("%02x", ips[b]);
            printf("%s\n", argv[1]);
        }
        return 0;
    }
    browser_ips(BROWSER_PATCHES[0].at, ips);
    assert(memcmp(ips, "IPS32\x01\x93\xb7\x08\x00\x04\x1f\x20\x03\xd5" "EEOF", 19) == 0);
    assert(ips[BROWSER_IPS_SIZE] == 0xAA);
    for (size_t i = 0; i < N_BROWSER_PATCHES; i++) {
        assert(strlen(BROWSER_PATCHES[i].build) == 40 && BROWSER_PATCHES[i].at % 4 == 0);
        for (size_t j = 0; j < i; j++)
            assert(strcmp(BROWSER_PATCHES[i].build, BROWSER_PATCHES[j].build) != 0);
    }
    puts("test_navegador: OK");
    return 0;
}
