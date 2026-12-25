#include "deluxe_mod.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include "deluxe.h"

#define MAX_FILE (8u << 20) // the biggest one is 1.5 MB
#define CONFIG "sdmc:/ultimate/ssbu_online_deluxe/config.toml"
#define HOC DELUXE_CONTENTS "/00FF0000636C6BFF" // Horizon OC's module, and also sys-clk's
#define SERVICE DELUXE_CONTENTS "/00FF0000BEEFB001" // ssbusync's, which asks that one
#define BRIDGE DELUXE_PLUGINS "/libssbu_oc_bridge.nro"
#define OURS "sdmc:/switch/preterna/overclock.txt" // exists: HOC was put there by Preterna

const char *const DELUXE_DOWNLOADS[N_DELUXE_DOWNLOADS] = {
    "WuBoytH/ozone/releases/latest/download/ozone.zip",
    "raytwo/arcropolis/releases/latest/download/release.zip",
    "ultimate-research/nro-hook-plugin/releases/latest/download/libnro_hook.nro",
    "HDR-Development/smashline/releases/latest/download/libsmashline_plugin.nro",
    "Coolsonickirby/imgui-smash/releases/latest/download/libimgui_smash.nro",
    "project-ultelier/ssbu-pia-interface/releases/latest/download/libssbu_pia_manager.nro",
    "project-ultelier/smash-ultelier/releases/latest/download/ssbusync.zip",
    "saad-script/ssbu-online-deluxe/releases/latest/download/" DELUXE_PLUGIN,
};

const char *const OVERCLOCK_DOWNLOADS[N_OVERCLOCK_DOWNLOADS] = {
    "project-ultelier/smash-ultelier/releases/latest/download/ssbusync.zip",
    "Horizon-OC/Horizon-OC/releases/latest/download/dist.zip",
};

enum { AWAY = -1, EMPTY = -2 };
typedef struct {
    int from; // which download, AWAY (only taken away) or EMPTY (a flag)
    const char *in_zip, *to;
} File;

// The menus of arcropolis: without them it complains every time the game starts.
// shortcut: a fixed list, take the whole ultimate/ folder if arcropolis renames or adds files.
#define MENU(file)                                                                                 \
    {1, "ultimate/arcropolis/resources/" file, "sdmc:/ultimate/arcropolis/resources/" file}

// The same files as its author's own script. The last two are the overclock of 1.4.3, which 2.0.0 asks
// to remove; without its boot2.flag the console no longer starts it.
static const File INSTALL[] = {
    {0, "exefs/main.npdm", DELUXE_GAME "/exefs/main.npdm"},
    {0, "exefs/subsdk9", DELUXE_GAME "/exefs/subsdk9"},
    {1, "libarcropolis.nro", DELUXE_PLUGINS "/libarcropolis.nro"},
    MENU("config.json"),
    MENU("ui/layout/menu/arcadia/arcadia/layout.arc"),
    MENU("ui/layout/menu/arcadia/arcadia_top/layout.arc"),
    MENU("ui/layout/menu/arcadia/arcadia_config/layout.arc"),
    MENU("ui/layout/menu/arcadia/arcadia_loglevel/layout.arc"),
    MENU("ui/layout/menu/arcadia/arcadia_workspace/layout.arc"),
    MENU("ui/layout/menu/arcadia/arcadia_changelog/layout.arc"),
    MENU("ui/message/msg_menu.xmsbt"),
    {2, NULL, DELUXE_PLUGINS "/libnro_hook.nro"},
    {3, NULL, DELUXE_PLUGINS "/libsmashline_plugin.nro"},
    {4, NULL, DELUXE_PLUGINS "/libimgui_smash.nro"},
    {5, NULL, DELUXE_PLUGINS "/libssbu_pia_manager.nro"},
    {6, "libssbusync.nro", DELUXE_PLUGINS "/libssbusync.nro"},
    {7, NULL, DELUXE_PLUGINS "/" DELUXE_PLUGIN},
    {AWAY, NULL, DELUXE_PLUGINS "/libnx_over.nro"},
    {AWAY, NULL, DELUXE_CONTENTS "/00FF0000A11CE0FF/flags/boot2.flag"},
};
static const File UNINSTALL[] = {
    {AWAY, NULL, DELUXE_PLUGINS "/" DELUXE_PLUGIN},
    {AWAY, NULL, DELUXE_PLUGINS "/libssbusync.nro"},
    {AWAY, NULL, DELUXE_PLUGINS "/libssbu_pia_manager.nro"},
    {AWAY, NULL, DELUXE_PLUGINS "/libnx_over.nro"},
    {AWAY, NULL, DELUXE_CONTENTS "/00FF0000A11CE0FF/flags/boot2.flag"},
};
// The first three only if the player does not have their own Horizon OC (OWN_HOC).
#define OWN_HOC 3
static const File OVERCLOCK[] = {
    {1, "00FF0000636C6BFF/exefs.nsp", HOC "/exefs.nsp"},
    {1, "00FF0000636C6BFF/toolbox.json", HOC "/toolbox.json"},
    {EMPTY, NULL, HOC "/flags/boot2.flag"},
    {0, "00FF0000BEEFB001/exefs.nsp", SERVICE "/exefs.nsp"},
    {EMPTY, NULL, SERVICE "/flags/boot2.flag"},
    {0, "libssbu_oc_bridge.nro", BRIDGE},
};
// The bridge goes too: without the service running, it could keep the game waiting for it.
static const File NO_OVERCLOCK[] = {
    {AWAY, NULL, HOC "/flags/boot2.flag"},
    {AWAY, NULL, SERVICE "/flags/boot2.flag"},
    {AWAY, NULL, BRIDGE},
};
#define COUNT(a) ((int)(sizeof a / sizeof *a))
#define MAX_FILES 24

// "key": "value", with or without the space. NULL if it is not there.
static const char *json_value(const char *json, const char *key) {
    char quoted[32];
    snprintf(quoted, sizeof quoted, "\"%s\"", key);
    const char *p = strstr(json, quoted);
    if (!p)
        return NULL;
    p += strlen(quoted);
    p += strspn(p, " :");
    return *p == '"' ? p + 1 : NULL;
}

bool deluxe_latest(const char *json, char tag[16], unsigned char sha[32]) {
    const char *p = json_value(json, "tag_name");
    if (!p || sscanf(p, "%15[0-9A-Za-z.-]", tag) != 1)
        return false;
    for (p = json; (p = json_value(p, "name")) && strncmp(p, DELUXE_PLUGIN "\"", sizeof DELUXE_PLUGIN);)
        ;
    const char *end = p ? strstr(p, "\"browser_download_url\"") : NULL; // the asset ends here
    p = p ? json_value(p, "digest") : NULL;
    if (!p || !end || p > end || strncmp(p, "sha256:", 7) != 0 ||
        strspn(p + 7, "0123456789abcdef") != 64)
        return false;
    for (int i = 0; i < 32; i++) {
        unsigned byte;
        sscanf(p + 7 + 2 * i, "%2x", &byte);
        sha[i] = (unsigned char)byte;
    }
    return true;
}

static unsigned le16(const unsigned char *p) { return p[0] | p[1] << 8; }

bool zip_get(const Buf *zip, const char *name, Buf *out) {
    const unsigned char *z = zip->data, *end = NULL;
    if (zip->len < 22)
        return false;
    for (size_t at = zip->len - 22; !end; at--) { // the last record: where the list of files is
        if (le32(z + at) == 0x06054b50)
            end = z + at;
        else if (at == 0 || at + 22 + 0xFFFF < zip->len)
            return false;
    }
    size_t at = le32(end + 16), list_end = end - z, want = strlen(name);
    for (unsigned n = le16(end + 10); n--;) {
        if (at + 46 > list_end || le32(z + at) != 0x02014b50)
            return false;
        const unsigned char *e = z + at;
        size_t name_len = le16(e + 28), packed = le32(e + 20), size = le32(e + 24);
        size_t head = le32(e + 42);
        if (at + 46 + name_len > list_end)
            return false;
        at += 46 + name_len + le16(e + 30) + le16(e + 32);
        if (name_len < want || memcmp(e + 46 + name_len - want, name, want) != 0 ||
            (name_len > want && e[46 + name_len - want - 1] != '/'))
            continue;
        if (size == 0 || size > MAX_FILE || head + 30 > zip->len)
            return false;
        size_t from = head + 30 + le16(z + head + 26) + le16(z + head + 28);
        if (from > zip->len || packed > zip->len - from || !(out->data = malloc(size)))
            return false;
        bool ok = false;
        if (le16(e + 10) == 0 && packed == size) {
            memcpy(out->data, z + from, size);
            ok = true;
        } else if (le16(e + 10) == 8) {
            z_stream s = {.next_in = (unsigned char *)z + from, .avail_in = packed,
                          .next_out = out->data, .avail_out = size};
            if (inflateInit2(&s, -MAX_WBITS) == Z_OK) {
                ok = inflate(&s, Z_FINISH) == Z_STREAM_END && s.total_out == size;
                inflateEnd(&s);
            }
        }
        out->len = size;
        if (ok && crc32(0, out->data, size) == le32(e + 16))
            return true;
        free(out->data);
        *out = (Buf){0};
        return false;
    }
    return false;
}

static bool there(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static void make_parents(const char *path) {
    char dir[256];
    snprintf(dir, sizeof dir, "%s", path);
    for (char *p = strchr(dir, '/'); p && (p = strchr(p + 1, '/')); *p = '/') {
        *p = 0;
        mkdir(dir, 0777); // EEXIST is fine
    }
}

static bool put(const char *path, const void *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;
    bool ok = len == 0 || fwrite(data, 1, len, f) == len;
    return fclose(f) == 0 && ok;
}

static void name_of(char out[128], const char *dir, const File *f, int i) {
    snprintf(out, 128, "%s/%02d-%s", dir, i, strrchr(f->to, '/') + 1);
}

// Everything is checked and written to DELUXE_WORK before the first file of the player's is moved.
static const char *prepare(const File *files, int n, const Buf *downloads) {
    static const unsigned char theirs[4] = {DELUXE_NEXTENDO}, ours[4] = {DELUXE_LANTERNA};
    char path[128];
    for (int i = 0; i < n; i++) {
        if (files[i].from == AWAY)
            continue;
        Buf f = {0}, unzipped = {0};
        const char *error = NULL, *type = strrchr(files[i].to, '.');
        if (files[i].from >= 0)
            f = downloads[files[i].from];
        if (files[i].in_zip) {
            if (!zip_get(&f, files[i].in_zip, &unzipped))
                error = "Una de las descargas llegó dañada o cambió de formato.";
            f = unzipped;
        }
        if (!error && type && strcmp(type, ".nro") == 0 &&
            (f.len < 0x80 || memcmp(f.data + 0x10, "NRO0", 4) != 0))
            error = "Una de las descargas llegó dañada o cambió de formato.";
        if (!error && strstr(files[i].to, "libssbusync") &&
            !deluxe_swap(f.data, f.len, theirs, ours))
            error = "Esta versión del mod todavía no funciona en Quickplay con Lanterna. Espera a una "
                    "Preterna más nueva.";
        name_of(path, DELUXE_WORK, &files[i], i);
        if (!error && !put(path, f.data, f.len))
            error = "No se pudo escribir en la SD. Revisa que tenga espacio libre.";
        free(unzipped.data);
        if (error)
            return error;
    }
    return NULL;
}

// Either all the files or none (see deluxe_install).
static const char *apply(const File *files, int n, const Buf *downloads) {
    char fresh[128], old[128];
    bool had[MAX_FILES], placed[MAX_FILES];
    make_parents(DELUXE_WORK "/");
    make_parents(DELUXE_BACKUP "/");
    const char *error = prepare(files, n, downloads);
    int i = 0;
    for (; !error && i < n; i++) {
        name_of(fresh, DELUXE_WORK, &files[i], i);
        name_of(old, DELUXE_BACKUP, &files[i], i);
        had[i] = there(files[i].to);
        placed[i] = false;
        if (had[i])
            remove(old); // from an earlier time
        if (had[i] && rename(files[i].to, old) != 0) {
            had[i] = false;
            error = "Un archivo está en uso. Cierra Smash y vuelve a intentarlo.";
        } else if (files[i].from != AWAY) {
            make_parents(files[i].to);
            placed[i] = rename(fresh, files[i].to) == 0;
            if (!placed[i])
                error = "No se pudo escribir en la SD. Revisa que tenga espacio libre.";
        }
    }
    while (error && i-- > 0) { // put back everything that was moved
        name_of(old, DELUXE_BACKUP, &files[i], i);
        if (placed[i])
            remove(files[i].to);
        if (had[i])
            rename(old, files[i].to);
    }
    for (i = 0; i < n; i++) {
        name_of(fresh, DELUXE_WORK, &files[i], i);
        remove(fresh);
    }
    rmdir(DELUXE_WORK);
    return error;
}

// The mod's own setting, on by default. The rest of the player's config.toml stays as it is.
static bool configure(bool overclock) {
    static char text[16 * 1024 + 1], out[sizeof text + 64];
    size_t n = 0;
    FILE *f = fopen(CONFIG, "rb");
    if (f) {
        n = fread(text, 1, sizeof text - 1, f);
        bool all = !ferror(f) && feof(f);
        fclose(f);
        if (!all)
            return false;
    }
    text[n] = 0;
    const char *value = overclock ? "true" : "false", *line = text;
    while (line && strncmp(line + strspn(line, " \t"), "overclocker", 11) != 0)
        line = (line = strchr(line, '\n')) ? line + 1 : NULL;
    const char *section = strncmp(text, "[render_config]", 15) == 0 ? text
                                                                    : strstr(text, "\n[render_config]");
    if (line) {
        size_t rest = strcspn(line, "\r\n");
        snprintf(out, sizeof out, "%.*soverclocker = %s%s", (int)(line - text), text, value,
                 line + rest);
    } else if (section) {
        const char *end = strchr(section, ']') + 1;
        snprintf(out, sizeof out, "%.*s\noverclocker = %s%s", (int)(end - text), text, value, end);
    } else {
        snprintf(out, sizeof out, "%s%s[render_config]\noverclocker = %s\n", text,
                 n && text[n - 1] != '\n' ? "\n" : "", value);
    }
    make_parents(CONFIG);
    return put(CONFIG, out, strlen(out));
}

const char *deluxe_install(const Buf downloads[N_DELUXE_DOWNLOADS]) {
    const char *error = apply(INSTALL, COUNT(INSTALL), downloads);
    if (!error)
        configure(overclock_is_on()); // if it fails, the mod looks for an overclock that is not there
    return error;
}

const char *deluxe_uninstall(void) {
    const char *error = overclock_is_on() ? overclock_off() : NULL;
    return error ? error : apply(UNINSTALL, COUNT(UNINSTALL), NULL);
}

bool overclock_is_on(void) { return there(SERVICE "/flags/boot2.flag"); }

static bool own_hoc(void) { return there("sdmc:/atmosphere/kips/hoc.kip") && there(HOC "/exefs.nsp"); }

const char *overclock_blocked(void) {
    if (own_hoc() || !there(HOC "/exefs.nsp") || there(OURS))
        return NULL;
    return "Ya tienes sys-clk u otro programa de velocidades. Quítalo antes de activar este.";
}

const char *overclock_on(const Buf downloads[N_OVERCLOCK_DOWNLOADS]) {
    const char *error = overclock_blocked();
    int skip = own_hoc() ? OWN_HOC : 0;
    if (error)
        return error;
    if (!skip && !put(OURS, "1", 1))
        return "No se pudo escribir en la SD. Revisa que tenga espacio libre.";
    error = apply(OVERCLOCK + skip, COUNT(OVERCLOCK) - skip, downloads);
    if (!error && !configure(true)) {
        overclock_off();
        error = "No se pudo cambiar la configuración del mod (config.toml).";
    }
    return error;
}

const char *overclock_off(void) {
    int skip = there(OURS) ? 0 : 1; // the player's own Horizon OC keeps starting
    const char *error = apply(NO_OVERCLOCK + skip, COUNT(NO_OVERCLOCK) - skip, NULL);
    if (!error && !configure(false))
        error = "No se pudo cambiar la configuración del mod (config.toml).";
    return error;
}
