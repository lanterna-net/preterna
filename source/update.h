// The release's version.txt, kept apart from the console code so that test/test_update.c checks it.
#pragma once
#include <stdbool.h>

// text is "<x.y.z> <sha256 of preterna.nro in hex>". True only if it is well formed and x.y.z is
// newer than current; then ver and sha hold what it says.
bool update_newer(const char *text, const char *current, char ver[16], unsigned char sha[32]);
