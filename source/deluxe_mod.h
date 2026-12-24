// Installs, updates and removes SSBU Online Deluxe and its overclock, when the player says so.
// Everything comes from its authors' own GitHub releases; none of it is in this app. No libnx here,
// so test/test_deluxe_mod.c checks it.
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define DELUXE_PLUGIN "libssbu_online_deluxe.nro"
#define DELUXE_GAME "sdmc:/atmosphere/contents/01006A800016E000"
#define DELUXE_PLUGINS DELUXE_GAME "/romfs/skyline/plugins"
#define DELUXE_CONTENTS "sdmc:/atmosphere/contents"
#define DELUXE_WORK "sdmc:/switch/preterna/deluxe" // the new files until they are all here
#define DELUXE_BACKUP "sdmc:/switch/preterna/respaldo-deluxe"
#define N_DELUXE_DOWNLOADS 8
#define N_OVERCLOCK_DOWNLOADS 2

typedef struct {
    unsigned char *data;
    size_t len;
} Buf;

// "owner/repo/releases/latest/download/file", in the order deluxe_install takes them.
extern const char *const DELUXE_DOWNLOADS[N_DELUXE_DOWNLOADS];
extern const char *const OVERCLOCK_DOWNLOADS[N_OVERCLOCK_DOWNLOADS]; // for overclock_on

// GitHub's answer about the latest release: its tag, and the SHA-256 of the plugin.
bool deluxe_latest(const char *json, char tag[16], unsigned char sha[32]);

// Takes the file whose path ends in `name` out of a zip. The caller frees out->data.
bool zip_get(const Buf *zip, const char *name, Buf *out);

// Puts the downloads in place, already adapted to Lanterna. Either all of them or none: what was there
// goes to DELUXE_BACKUP, and comes back if something fails. NULL if it worked, or what went wrong.
const char *deluxe_install(const Buf downloads[N_DELUXE_DOWNLOADS]);

// Takes away the mod and what only it uses. The loader and the plugins other mods share stay.
const char *deluxe_uninstall(void);

// The mod's own overclock: during a match it asks Horizon OC's module for CPU 1785, GPU 921 and RAM
// 1600 MHz. Preterna installs only that module, never its kip or its exosphere.bin: those raise the RAM
// above its official speed, which can corrupt the SD, and change how the console boots.
bool overclock_is_on(void);
const char *overclock_blocked(void); // why it cannot be turned on here, or NULL
const char *overclock_on(const Buf downloads[N_OVERCLOCK_DOWNLOADS]);
const char *overclock_off(void);
