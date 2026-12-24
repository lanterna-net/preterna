// The console's browser (it shows the "link your account" page) has its own certificate check, apart
// from the ssl module's, and no way to add a CA. Atmosphere applies these patches
// (atmosphere/nro_patches) to it: one NOP over the branch before CURLOPT_SSL_VERIFYHOST and
// VERIFYPEER, so both are off. Games and accounts do not go through here.
// The places come from OpenPak's switch-patcher. 22.5.0 and 23.5.0 were also checked against the
// browser of those systems; 23.0 and 23.6.0 were not.
#pragma once
#include <string.h>

#define BROWSER_IPS_SIZE 19

typedef struct {
    const char *build;  // build id of the browser's webkit_wkc.nro: any other one ignores the patch
    unsigned at;
} BrowserPatch;

static const BrowserPatch BROWSER_PATCHES[] = {
    {"E473F7D6298D8883E94A9AFE4F7D3A402A63DA0C", 0x0193B708}, // 22.5.0
    {"FED959FD18EAD21B0339B52520B607262E62179A", 0x0193BEFC}, // 23.0.0 and 23.0.1
    {"B737C8C2EE93AB3DF72779D38FFC877F45BDC49D", 0x0193CE8C}, // 23.5.0
    {"D50BEC049FC1AFE75BC33028213CF9BE8772D2CF", 0x0193E360}, // 23.6.0
};
#define N_BROWSER_PATCHES (sizeof BROWSER_PATCHES / sizeof *BROWSER_PATCHES)

// IPS32: "IPS32", one record (address, size 4, NOP), "EEOF".
static inline void browser_ips(unsigned at, unsigned char out[BROWSER_IPS_SIZE]) {
    memcpy(out, "IPS32\0\0\0\0\0\x04\x1f\x20\x03\xd5" "EEOF", BROWSER_IPS_SIZE);
    for (int i = 0; i < 4; i++)
        out[5 + i] = at >> (24 - 8 * i);
}
