// Installs, updates, overclocks and removes the mod on a made-up SD (the folder "sd" of the current
// one) and on made-up downloads. With a folder as argument it uses the real ones: d0..d7 in the order
// of DELUXE_DOWNLOADS, d8 the Horizon OC zip, and GitHub's answer in api.json.
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *sd(const char *path);
static FILE *sd_fopen(const char *path, const char *mode) { return fopen(sd(path), mode); }
static int sd_stat(const char *path, struct stat *st) { return stat(sd(path), st); }
static int sd_remove(const char *path) { return remove(sd(path)); }
static int sd_rmdir(const char *path) { return rmdir(sd(path)); }
static int sd_mkdir(const char *path, int mode) {
#ifdef _WIN32
    (void)mode;
    return mkdir(sd(path));
#else
    return mkdir(sd(path), (mode_t)mode);
#endif
}
static void make_sd(void) { sd_mkdir("sdmc:/", 0777); }
static const char *stuck; // a file in use: it cannot be moved
static int sd_rename(const char *from, const char *to);

#define fopen sd_fopen
#define stat(path, st) sd_stat(path, st)
#define remove sd_remove
#define rmdir sd_rmdir
#define mkdir sd_mkdir
#define rename sd_rename
#include "../source/deluxe_mod.c"
#undef fopen
#undef stat
#undef remove
#undef rmdir
#undef mkdir
#undef rename

#include <assert.h>

static const char *sd(const char *path) { // "sdmc:/x" -> "sd/x"; two at once, for rename
    static char out[4][300];
    static int turn;
    char *p = out[turn++ & 3];
    snprintf(p, sizeof out[0], "sd%s", strchr(path, '/'));
    return p;
}

static int sd_rename(const char *from, const char *to) {
    struct stat st;
    // FAT does not replace a file, and Windows neither
    return (stuck && strcmp(from, stuck) == 0) || stat(sd(to), &st) == 0 ? -1
                                                                         : rename(sd(from), sd(to));
}

static Buf load(const char *dir, const char *name) {
    char path[300];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    assert(f);
    Buf b = {malloc(MAX_FILE), 0};
    b.len = fread(b.data, 1, MAX_FILE - 1, f);
    b.data[b.len] = 0;
    fclose(f);
    return b;
}

static bool is(const char *path, const char *text) {
    if (!there(path))
        return text == NULL;
    Buf b = load("sd", strchr(path, '/') + 1);
    bool same = text && b.len == strlen(text) && memcmp(b.data, text, b.len) == 0;
    free(b.data);
    return same;
}

static void set(const char *path, const char *text) {
    make_parents(path);
    assert(put(path, text, strlen(text)));
}

static void installed(bool yes) {
    for (int i = 0; i < COUNT(INSTALL); i++)
        assert(there(INSTALL[i].to) == (yes && INSTALL[i].from != AWAY));
}

// A zip with the files stored, enough for zip_get.
static Buf zip(int n, const char *const *names, const Buf *files) {
    Buf z = {calloc(1, 64 * 1024), 0};
    size_t at[16], list;
    for (int i = 0; i < n; i++) {
        size_t len = strlen(names[i]);
        at[i] = z.len;
        z.data[z.len + 26] = (unsigned char)len;
        memcpy(z.data + z.len + 30, names[i], len);
        memcpy(z.data + z.len + 30 + len, files[i].data, files[i].len);
        z.len += 30 + len + files[i].len;
    }
    list = z.len;
    for (int i = 0; i < n; i++) {
        unsigned char *e = z.data + z.len;
        size_t len = strlen(names[i]);
        put_le32(e, 0x02014b50);
        put_le32(e + 16, crc32(0, files[i].data, files[i].len));
        put_le32(e + 20, files[i].len);
        put_le32(e + 24, files[i].len);
        e[28] = (unsigned char)len;
        put_le32(e + 42, at[i]);
        memcpy(e + 46, names[i], len);
        z.len += 46 + len;
    }
    put_le32(z.data + z.len, 0x06054b50);
    z.data[z.len + 10] = (unsigned char)n;
    put_le32(z.data + z.len + 16, list);
    z.len += 22;
    return z;
}

int main(int argc, char **argv) {
    unsigned char sha[32];
    char tag[16];
    Buf d[9], out = {0};
    assert(!there("sdmc:/atmosphere")); // start from an empty folder
    make_sd();

    if (argc == 2) {
        for (int i = 0; i < 9; i++) {
            char name[8];
            snprintf(name, sizeof name, "d%d", i);
            d[i] = load(argv[1], name);
        }
        Buf api = load(argv[1], "api.json");
        assert(deluxe_latest((char *)api.data, tag, sha));
        printf("latest: %s, sha %02x%02x%02x\n", tag, sha[0], sha[1], sha[2]);
    } else {
        static unsigned char nro[0x200] = {[0x10] = 'N', 'R', 'O', '0', [0x25] = 2}, sync[0x200];
        memcpy(sync, nro, sizeof nro);
        put_le32(sync + 0x100, 0x5290E060u); // loads 3.135.232.168
        put_le32(sync + 0x104, 0x72B51D00u);
        Buf plain = {nro, sizeof nro}, s = {sync, sizeof sync}, text = {(unsigned char *)"x", 1};
        d[0] = zip(2, (const char *const[]){"exefs/main.npdm", "exefs/subsdk9"},
                   (Buf[]){text, text});
        d[1] = zip(9,
                   (const char *const[]){"a/libarcropolis.nro",
                                         "ultimate/arcropolis/resources/config.json",
                                         "ultimate/arcropolis/resources/ui/layout/menu/arcadia/arcadia/layout.arc",
                                         "ultimate/arcropolis/resources/ui/layout/menu/arcadia/arcadia_top/layout.arc",
                                         "ultimate/arcropolis/resources/ui/layout/menu/arcadia/arcadia_config/layout.arc",
                                         "ultimate/arcropolis/resources/ui/layout/menu/arcadia/arcadia_loglevel/layout.arc",
                                         "ultimate/arcropolis/resources/ui/layout/menu/arcadia/arcadia_workspace/layout.arc",
                                         "ultimate/arcropolis/resources/ui/layout/menu/arcadia/arcadia_changelog/layout.arc",
                                         "ultimate/arcropolis/resources/ui/message/msg_menu.xmsbt"},
                   (Buf[]){plain, text, text, text, text, text, text, text, text});
        d[2] = d[3] = d[4] = d[5] = d[7] = plain;
        d[6] = zip(3,
                   (const char *const[]){"a/libssbusync.nro", "a/libssbu_oc_bridge.nro",
                                         "a/00FF0000BEEFB001/exefs.nsp"},
                   (Buf[]){s, plain, text});
        d[8] = zip(2,
                   (const char *const[]){"c/00FF0000636C6BFF/exefs.nsp",
                                         "c/00FF0000636C6BFF/toolbox.json"},
                   (Buf[]){text, text});
        Buf z = load("test/fixtures", "deluxe.zip");
        assert(zip_get(&z, "libssbusync.nro", &out) && out.len == 5500); // not "otrolibssbusync.nro"
        assert(memcmp(out.data, "comprimido", 10) == 0);
        free(out.data);
        assert(zip_get(&z, "exefs/subsdk9", &out) && out.len == 8);
        free(out.data);
        assert(!zip_get(&z, "nada", &out));
        for (size_t n = 0; n < z.len; n++) // cut anywhere: refused, never read past the end
            assert(!zip_get(&(Buf){z.data, n}, "exefs/subsdk9", &out));
        char json[400];
        snprintf(json, sizeof json,
                 "{\"tag_name\": \"v2.0.0\",\"assets\":[{\"name\":\"otro.nro\",\"digest\":\"sha256:"
                 "%064d\",\"browser_download_url\":\"\"},{\"name\": \"" DELUXE_PLUGIN "\","
                 "\"digest\":\"sha256:ab%062d\",\"browser_download_url\":\"\"}]}", 0, 0);
        assert(deluxe_latest(json, tag, sha) && strcmp(tag, "v2.0.0") == 0 && sha[0] == 0xab);
        assert(!deluxe_latest("{\"message\":\"API rate limit exceeded\"}", tag, sha));
    }
    const Buf oc[2] = {d[6], d[8]};

    // An older version with its old overclock, another mod, and settings of the player's own.
    set(DELUXE_PLUGINS "/" DELUXE_PLUGIN, "viejo");
    set(DELUXE_PLUGINS "/libssbusync.nro", "viejo");
    set(DELUXE_PLUGINS "/libnx_over.nro", "viejo");
    set(DELUXE_PLUGINS "/otro.nro", "mio");
    set(DELUXE_CONTENTS "/00FF0000A11CE0FF/flags/boot2.flag", "");
    set(CONFIG, "[a]\nb = 1\n[render_config]\nc = 2\n");

    // Something fails halfway, or a download is broken: everything as it was.
    stuck = DELUXE_PLUGINS "/" DELUXE_PLUGIN;
    assert(deluxe_install(d));
    stuck = NULL;
    Buf good = d[6];
    d[6].len /= 2;
    assert(deluxe_install(d));
    d[6] = good;
    assert(is(DELUXE_PLUGINS "/" DELUXE_PLUGIN, "viejo") && !there(DELUXE_GAME "/exefs/subsdk9"));
    assert(is(DELUXE_PLUGINS "/libssbusync.nro", "viejo"));
    assert(is(DELUXE_PLUGINS "/libnx_over.nro", "viejo") && !there(DELUXE_WORK));

    // Update, and once more on top. The new plugin points to Lanterna.
    for (int i = 0; i < 2; i++) {
        const char *error = deluxe_install(d);
        if (error)
            puts(error);
        assert(!error);
        installed(true);
    }
    static const unsigned char theirs[4] = {DELUXE_NEXTENDO}, ours[4] = {DELUXE_LANTERNA};
    out = load("sd", strchr(DELUXE_PLUGINS "/libssbusync.nro", '/') + 1);
    assert(!deluxe_swap(out.data, out.len, theirs, ours) &&
           deluxe_swap(out.data, out.len, ours, theirs));
    assert(is(CONFIG, "[a]\nb = 1\n[render_config]\noverclocker = false\nc = 2\n"));
    assert(is(DELUXE_PLUGINS "/otro.nro", "mio"));

    // Overclock: not over the player's own sys-clk; on, off and on.
    assert(!overclock_is_on());
    set(HOC "/exefs.nsp", "sys-clk");
    assert(overclock_on(oc) && !overclock_is_on() && is(HOC "/exefs.nsp", "sys-clk"));
    sd_remove(HOC "/exefs.nsp");
    for (int i = 0; i < 2; i++) {
        assert(!overclock_on(oc) && overclock_is_on() && there(BRIDGE));
        assert(there(HOC "/flags/boot2.flag") && there(SERVICE "/exefs.nsp"));
        assert(is(CONFIG, "[a]\nb = 1\n[render_config]\noverclocker = true\nc = 2\n"));
        assert(!deluxe_install(d) && overclock_is_on()); // an update keeps it on
        assert(is(CONFIG, "[a]\nb = 1\n[render_config]\noverclocker = true\nc = 2\n"));
        assert(!overclock_off() && !overclock_is_on() && !there(BRIDGE));
        assert(!there(HOC "/flags/boot2.flag"));
        assert(is(CONFIG, "[a]\nb = 1\n[render_config]\noverclocker = false\nc = 2\n"));
    }
    // Never what touches the console's boot.
    assert(!there("sdmc:/atmosphere/exosphere.bin") && !there("sdmc:/atmosphere/kips/hoc.kip"));

    // With the player's own Horizon OC, only the mod's side comes and goes.
    sd_remove(OURS);
    set("sdmc:/atmosphere/kips/hoc.kip", "suyo");
    set(HOC "/exefs.nsp", "suyo");
    set(HOC "/flags/boot2.flag", "");
    assert(!overclock_on(oc) && overclock_is_on() && is(HOC "/exefs.nsp", "suyo"));

    // Uninstalling turns it off too. The loader and the other mods stay.
    assert(!deluxe_uninstall() && !overclock_is_on() && there(HOC "/flags/boot2.flag"));
    assert(!there(DELUXE_PLUGINS "/" DELUXE_PLUGIN) && !there(DELUXE_PLUGINS "/libssbusync.nro"));
    assert(there(DELUXE_GAME "/exefs/subsdk9") && is(DELUXE_PLUGINS "/otro.nro", "mio"));

    // Without a config.toml.
    sd_remove(CONFIG);
    assert(!deluxe_install(d) && is(CONFIG, "[render_config]\noverclocker = false\n"));
    puts("deluxe_mod: OK");
    return 0;
}
