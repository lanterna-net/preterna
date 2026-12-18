// Host test: the C CertStore editor must produce byte for byte what build-certstore.py produced
// (fixtures made from synthetic stores, no Nintendo data), and be idempotent.
//   cc -std=c11 -Wall -Wextra -Werror -Isource test/test_certstore.c source/certstore.c && ./a.out
#include "../source/ca_lanterna.h"
#include "../source/certstore.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *slurp(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        exit(1);
    }
    static unsigned char buf[4096];
    *len = fread(buf, 1, sizeof buf, f);
    fclose(f);
    unsigned char *c = malloc(*len);
    memcpy(c, buf, *len);
    return c;
}

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: FAILED %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                   \
        }                                                               \
    } while (0)

// SHA-256 of LANTERNA_CA_DER (its fingerprint), so the test needs no crypto library.
static const unsigned char CA_SHA256[32] = {
    0x50, 0x81, 0x59, 0x59, 0xAD, 0xBB, 0x0E, 0xDA, 0x31, 0x15, 0x0E, 0x7F, 0x48, 0x87, 0xBB, 0x94,
    0xB5, 0xFC, 0xFF, 0xC8, 0x5E, 0xD4, 0x96, 0x0C, 0xB2, 0xC9, 0x71, 0xE9, 0x10, 0x52, 0x65, 0x2A};

int main(void) {
    size_t in_len, want_len, out_len, again_len;
    int added;

    unsigned char *in = slurp("test/fixtures/trusted-in.bdf", &in_len);
    unsigned char *want = slurp("test/fixtures/trusted-out.bdf", &want_len);
    CHECK(!bdf_has_der(in, in_len, LANTERNA_CA_DER, sizeof LANTERNA_CA_DER));
    unsigned char *out = bdf_add_ca(in, in_len, LANTERNA_CA_DER, sizeof LANTERNA_CA_DER, &out_len, &added);
    CHECK(out && added && out_len == want_len && memcmp(out, want, want_len) == 0);
    CHECK(bdf_has_der(out, out_len, LANTERNA_CA_DER, sizeof LANTERNA_CA_DER));
    unsigned char *again = bdf_add_ca(out, out_len, LANTERNA_CA_DER, sizeof LANTERNA_CA_DER, &again_len, &added);
    CHECK(again && !added && again_len == out_len && memcmp(again, out, out_len) == 0);

    in = slurp("test/fixtures/fp-in.bdf", &in_len);
    want = slurp("test/fixtures/fp-out.bdf", &want_len);
    out = bdf_add_fingerprint(in, in_len, CA_SHA256, &out_len, &added);
    CHECK(out && added && out_len == want_len && memcmp(out, want, want_len) == 0);
    again = bdf_add_fingerprint(out, out_len, CA_SHA256, &again_len, &added);
    CHECK(again && !added && again_len == out_len);

    // Damaged files are refused, never read past their end.
    CHECK(!bdf_add_ca((const unsigned char *)"sslX\1\0\0\0", 8, LANTERNA_CA_DER, 4, &out_len, &added));
    unsigned char cut[24] = "sslT\1\0\0\0";
    cut[16] = 200; // size 200 in a 24-byte file
    CHECK(!bdf_add_ca(cut, sizeof cut, LANTERNA_CA_DER, 4, &out_len, &added));
    CHECK(!bdf_add_ca(want, 6, LANTERNA_CA_DER, 4, &out_len, &added));

    puts("certstore: OK");
    return 0;
}
