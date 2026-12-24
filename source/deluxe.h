// SSBU Online Deluxe in Quickplay. Its plugin (libssbusync.nro) only turns on there if Smash's
// server names point to one of the two addresses written in it, both Nextendo's. This swaps one for
// Lanterna's in the copy the player already has: the mod is not ours, so none of it is in this app.
// Swapping back gives the original file byte by byte.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define DELUXE_NEXTENDO 3, 135, 232, 168
#define DELUXE_LANTERNA 57, 156, 67, 83 // SERVER_IP
#define DELUXE_SITES 8                  // 1.4.3 loads it in three places, 2.0.0 in two

static inline unsigned le32(const unsigned char *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24;
}

static inline void put_le32(unsigned char *p, unsigned v) {
    for (int i = 0; i < 4; i++)
        p[i] = v >> 8 * i;
}

// An address is loaded by two ARM64 instructions: movz wN, #low; movk wN, #high, lsl #16.
// Changes every place that loads `from`. False, and nothing is changed: there is none, or one of them
// is not written like that.
static inline bool deluxe_swap(unsigned char *nro, size_t len, const unsigned char from[4],
                               const unsigned char to[4]) {
    size_t at[DELUXE_SITES][2], n = 0;
    unsigned movz = 0x52800000u | (unsigned)(from[0] | from[1] << 8) << 5;
    unsigned movk = 0x72A00000u | (unsigned)(from[2] | from[3] << 8) << 5;
    if (len < 0x80 || memcmp(nro + 0x10, "NRO0", 4) != 0)
        return false;
    size_t text = le32(nro + 0x24) & ~3u; // the code: from the start of the file to here
    if (text > len)
        return false;
    for (size_t i = 0; i < text; i += 4) {
        unsigned reg = le32(nro + i) & 31;
        if (le32(nro + i) != (movk | reg))
            continue;
        size_t back = 4;
        while (back <= 24 && back <= i && le32(nro + i - back) != (movz | reg))
            back += 4;
        if (back > 24 || back > i || n == DELUXE_SITES)
            return false;
        at[n][0] = i - back;
        at[n++][1] = i;
    }
    if (n == 0)
        return false;
    movz = 0x52800000u | (unsigned)(to[0] | to[1] << 8) << 5;
    movk = 0x72A00000u | (unsigned)(to[2] | to[3] << 8) << 5;
    for (size_t i = 0; i < n; i++) {
        put_le32(nro + at[i][0], movz | (le32(nro + at[i][0]) & 31));
        put_le32(nro + at[i][1], movk | (le32(nro + at[i][1]) & 31));
    }
    return true;
}
