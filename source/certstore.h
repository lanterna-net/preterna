// The console's trusted-CA store (system data 0100000000000800, "CertStore"), edited in memory.
// Format of ssl_TrustedCerts.bdf and ssl_CaFingerprints.bdf (checked on firmware 22.5.0):
//   "sslT" + count u32, then count entries [id u32, flag u32, size u32, offset u32]
//   (offset counted from byte 8), then the data, each item aligned to 4 bytes.
// Pure C with no libnx, so test/test_certstore.c runs it on a PC.
#pragma once
#include <stddef.h>

#define EV_OID "2.23.140.1.1" // CA/Browser Forum EV policy: the account applet wants EV

// Adds der as a trusted CA (flag 1, new id). Returns a malloc'd file, or NULL if orig is not a
// valid store. *added = 0 when the CA was already there (the copy is then unchanged).
unsigned char *bdf_add_ca(const unsigned char *orig, size_t len, const unsigned char *der,
                          size_t der_len, size_t *out_len, int *added);

// Adds sha256(DER) + EV_OID + NUL to ssl_CaFingerprints.bdf, same rules as bdf_add_ca.
unsigned char *bdf_add_fingerprint(const unsigned char *orig, size_t len,
                                   const unsigned char sha256[32], size_t *out_len, int *added);

// 1 if the store holds this exact DER (i.e. it is a Lanterna store already).
int bdf_has_der(const unsigned char *bdf, size_t len, const unsigned char *der, size_t der_len);
