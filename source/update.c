#include "update.h"

#include <stdio.h>
#include <string.h>

bool update_newer(const char *text, const char *current, char ver[16], unsigned char sha[32]) {
    unsigned a[3], b[3];
    char hex[65];
    if (sscanf(text, "%15[0-9.] %64[0-9a-f]", ver, hex) != 2 || strlen(hex) != 64 ||
        sscanf(ver, "%3u.%3u.%3u", &a[0], &a[1], &a[2]) != 3 ||
        sscanf(current, "%3u.%3u.%3u", &b[0], &b[1], &b[2]) != 3)
        return false;
    for (int i = 0; i < 32; i++) {
        unsigned byte;
        sscanf(hex + 2 * i, "%2x", &byte);
        sha[i] = (unsigned char)byte;
    }
    for (int i = 0; i < 3; i++)
        if (a[i] != b[i])
            return a[i] > b[i];
    return false;
}
