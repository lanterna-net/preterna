// Checks when Preterna offers an update: only a well-formed version.txt with a newer version.
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../source/update.h"

#define SHA "00ff10aa00ff10aa00ff10aa00ff10aa00ff10aa00ff10aa00ff10aa00ff10ab"

int main(void) {
    char ver[16];
    unsigned char sha[32];
    assert(update_newer("1.2.0 " SHA "\n", "1.1.1", ver, sha));
    assert(strcmp(ver, "1.2.0") == 0 && sha[0] == 0 && sha[1] == 0xff && sha[31] == 0xab);
    assert(update_newer("1.10.0 " SHA, "1.9.9", ver, sha)); // numbers, not text
    assert(!update_newer("1.2.0 " SHA, "1.2.0", ver, sha));
    assert(!update_newer("1.1.9 " SHA, "1.2.0", ver, sha));
    assert(!update_newer("2.0.0 abc123", "1.2.0", ver, sha));
    assert(!update_newer("2.0 " SHA, "1.2.0", ver, sha));
    assert(!update_newer("<html>Not Found</html>", "1.2.0", ver, sha) && !update_newer("", "1.2.0", ver, sha));
    puts("test_update: OK");
    return 0;
}
