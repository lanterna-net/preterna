// Checks the ssl patches: byte for byte the 22.5.0 one that works on a console, and one per build.
#include <assert.h>
#include <stdio.h>

#include "../source/certificados.h"

int main(int argc, char **argv) {
    unsigned char ips[SSL_IPS_SIZE + 1];
    ips[SSL_IPS_SIZE] = 0xAA; // never written past the end
    if (argc > 1) { // prints them all, to compare with others
        for (size_t i = 0; i < N_SSL_PATCHES; i++) {
            ssl_ips(SSL_PATCHES[i].at, ips);
            printf("%s ", SSL_PATCHES[i].build);
            for (int b = 0; b < SSL_IPS_SIZE; b++)
                printf("%02x", ips[b]);
            printf("%s\n", argv[1]);
        }
        return 0;
    }
    ssl_ips(SSL_PATCHES[0].at, ips);
    assert(memcmp(ips, "IPS32\x00\x10\x6a\x80\x00\x04\x08\x00\x80\xd2"
                       "\x00\x10\x7a\xcc\x00\x04\x13\x00\x00\x14"
                       "\x00\x10\x7b\x20\x00\x04\x08\x00\x08\x52" "EEOF", SSL_IPS_SIZE) == 0);
    assert(ips[SSL_IPS_SIZE] == 0xAA);
    for (size_t i = 0; i < N_SSL_PATCHES; i++) {
        assert(strlen(SSL_PATCHES[i].build) == 40);
        for (size_t j = 0; j < i; j++)
            assert(strcmp(SSL_PATCHES[i].build, SSL_PATCHES[j].build) != 0);
    }
    puts("test_certificados: OK");
    return 0;
}
