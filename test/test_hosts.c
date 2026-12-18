// Checks the hosts text Preterna writes: the never-Nintendo floor first, then the server's list,
// then telemetry; and that Lanterna hosts files are told apart from the rest.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../source/hosts.h"

#define IP "57.156.67.83"

static bool points(const char *s) { return hosts_points_to(s, strlen(s), IP); }

int main(void) {
    const char list[] = "# lista del servidor\n" IP " *.nintendo.net\n"
                        "57.156.58.131 nncs2-*.n.n.srv.nintendo.net"; // no final newline
    size_t n = 0;
    char *h = hosts_compose(list, strlen(list), &n);
    assert(h && n == strlen(h));
    const char *line = h; // the first line that is not a comment is the floor: every other wins
    while (*line == '#')
        line = strchr(line, '\n') + 1;
    assert(strncmp(line, HOSTS_FLOOR, strlen(HOSTS_FLOOR)) == 0);
    const char *in = strstr(h, list);
    assert(in && in[strlen(list)] == '\n');
    size_t t = strlen(HOSTS_TELEMETRY);
    assert(n > t && strcmp(h + n - t, HOSTS_TELEMETRY) == 0);
    free(h);

    assert(points(IP " *.nintendo.net\n") && points("\t " IP "\tx\n") && points("# c\n" IP " x"));
    assert(!points("# " IP " en un comentario\n") && !points("57.156.67.830 x\n") && !points(IP));
    assert(!points(HOSTS_NINTENDO_BLOCKED));
    puts("test_hosts: OK");
    return 0;
}
