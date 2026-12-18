#include "hosts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HEAD "# Preterna, modo Lanterna. Gana la ultima linea que coincide.\n" HOSTS_FLOOR

char *hosts_compose(const char *list, size_t len, size_t *out_len) {
    const char *nl = len > 0 && list[len - 1] != '\n' ? "\n" : "";
    // The texts go in as %s: the telemetry line has '%' in it.
    int n = snprintf(NULL, 0, "%s%.*s%s%s", HEAD, (int)len, list, nl, HOSTS_TELEMETRY);
    char *out = n > 0 ? malloc((size_t)n + 1) : NULL;
    if (out) {
        snprintf(out, (size_t)n + 1, "%s%.*s%s%s", HEAD, (int)len, list, nl, HOSTS_TELEMETRY);
        *out_len = (size_t)n;
    }
    return out;
}

bool hosts_points_to(const char *t, size_t len, const char *ip) {
    size_t n = strlen(ip);
    for (size_t i = 0; i < len; i++) { // i is at the start of a line here
        while (i < len && (t[i] == ' ' || t[i] == '\t'))
            i++;
        if (len - i > n && memcmp(t + i, ip, n) == 0 && (t[i + n] == ' ' || t[i + n] == '\t'))
            return true;
        while (i < len && t[i] != '\n')
            i++;
    }
    return false;
}
