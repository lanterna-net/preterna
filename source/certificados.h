// Atmosphere does not hand the CA store of contents/0100000000000800 to the ssl module, which starts
// before its fs.mitm looks at it, so a console with only Preterna rejected the server (2123-0308).
// These patches (atmosphere/exefs_patches) are the well-known disable_ca_verification that Prelude
// and OpenPak also install: the ssl module accepts any certificate while Atmosphere runs. The bytes
// are the same as theirs, so having both sets on the SD is harmless.
// 22.5.0 and 23.5.0 were checked against the ssl module of those systems; 23.0 is the same build as
// 23.5.0. 23.6.0 comes from OpenPak's switch-patcher and was not checked.
#pragma once
#include <string.h>

#define SSL_IPS_SIZE 39

typedef struct {
    const char *build; // build id of the ssl module: any other one ignores the patch
    unsigned at[3];
} SslPatch;

static const SslPatch SSL_PATCHES[] = {
    {"558136EE88623F02F8CB58F574E9BED0E14E5818", {0x106A80, 0x107ACC, 0x107B20}}, // 22.5.0
    {"A60F17844E189167A4E4768F9F15ACF0A9619384", {0x1081E8, 0x109234, 0x109288}}, // 23.0.x, 23.5.0
    {"FCBFCD484A9B4B6B6187CBBE4A838E9F064E694E", {0x1081E8, 0x109234, 0x109288}}, // 23.6.0
};
#define N_SSL_PATCHES (sizeof SSL_PATCHES / sizeof *SSL_PATCHES)

// IPS32: "IPS32", three records (address, size 4, instruction), "EEOF".
static inline void ssl_ips(const unsigned at[3], unsigned char out[SSL_IPS_SIZE]) {
    memcpy(out, "IPS32"
                "\0\0\0\0\0\x04\x08\x00\x80\xd2"  // mov x8, #0
                "\0\0\0\0\0\x04\x13\x00\x00\x14"  // b +0x4c
                "\0\0\0\0\0\x04\x08\x00\x08\x52"  // eor w8, w0, #0x1000000
                "EEOF", SSL_IPS_SIZE);
    for (int r = 0; r < 3; r++)
        for (int i = 0; i < 4; i++)
            out[5 + 10 * r + i] = at[r] >> (24 - 8 * i);
}
