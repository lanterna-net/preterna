// Preterna: switches this console from Nintendo mode to Lanterna mode, and back.
//
// Lanterna mode is two things on the SD, both read by Atmosphere when the console boots:
//   1. atmosphere/hosts/<emummc|sysmmc>.txt: Nintendo's server names point to Lanterna's server.
//      Downloaded from the server itself, over TLS checked against the Lanterna CA only.
//   2. atmosphere/contents/0100000000000800/romfs/: this console's own CA store plus the
//      Lanterna CA. Built here from the console's own system data, so no Nintendo file is
//      ever downloaded or shared, and certificate checking stays on.
// Whatever was there before is moved to sdmc:/switch/preterna/respaldo and put back by "volver".
// On-screen text has no accents: the libnx console font only has ASCII.
#include <curl/curl.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <switch.h>
#include <unistd.h>

#include "ca_lanterna.h"
#include "certstore.h"

#define VERSION "1.0.0"
#define SERVER_IP "57.156.67.83"
#define HOSTS_URL "https://api.lanterna.test/switch/hosts.txt"
#define PAGE_URL "https://" SERVER_IP "/"

#define BASE "sdmc:/switch/preterna"
#define STATE BASE "/activo.txt" // exists = Lanterna mode; holds the hosts file name we wrote
#define CA_FILE BASE "/ca-lanterna.pem"
#define BACKUP BASE "/respaldo"
#define BACKUP_HOSTS BACKUP "/hosts"
#define HOSTS_DIR "sdmc:/atmosphere/hosts"
#define CS_DIR "sdmc:/atmosphere/contents/0100000000000800"
#define CS_ROMFS CS_DIR "/romfs"
#define CS_BACKUP BACKUP "/0100000000000800"
#define CERTSTORE_ID 0x0100000000000800ULL
#define EXOSPHERE_EMUMMC_TYPE ((SplConfigItem)65007) // Atmosphere's spl extension

// Same names as stack/run/build-certstore.py: the ssl module reads either TrustedCerts file.
static const char *const CS_FILES[] = {"ssl_TrustedCerts.bdf", "ssl_TrustedCerts.Ounce.bdf",
                                       "ssl_CaFingerprints.bdf"};
static const char *const HOSTS_NAMES[] = {"emummc.txt", "sysmmc.txt", "default.txt"};

typedef struct {
    unsigned char *data;
    size_t len;
} Buf;

static void say(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    consoleUpdate(NULL);
}

static bool exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static void mkdir_ok(const char *path) { mkdir(path, 0777); } // EEXIST is fine

static bool read_file(const char *path, Buf *b) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    b->len = 0;
    b->data = malloc(1 << 20);
    if (b->data)
        b->len = fread(b->data, 1, 1 << 20, f);
    bool ok = b->data && !ferror(f) && feof(f); // a CA store is a few hundred KB at most
    fclose(f);
    if (!ok) {
        free(b->data);
        b->data = NULL;
    }
    return ok;
}

static bool write_file(const char *path, const void *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;
    bool ok = fwrite(data, 1, len, f) == len;
    return (fclose(f) == 0) && ok;
}

static bool same_content(const char *path, const Buf *want) {
    Buf b = {0};
    bool same = read_file(path, &b) && b.len == want->len && memcmp(b.data, want->data, b.len) == 0;
    free(b.data);
    return same;
}

// The hosts file Atmosphere reads in the mode running now (dnsmitm_host_redirection.cpp).
static const char *hosts_target(bool *emummc) {
    u64 type = 0;
    Result rc = splInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = splGetConfig(EXOSPHERE_EMUMMC_TYPE, &type);
        splExit();
    }
    *emummc = R_SUCCEEDED(rc) && type != 0;
    return R_FAILED(rc) ? "default.txt" : type ? "emummc.txt" : "sysmmc.txt";
}

static bool read_state(char *name, size_t size) {
    Buf b = {0};
    if (!read_file(STATE, &b))
        return false;
    for (size_t i = 0; i < sizeof HOSTS_NAMES / sizeof *HOSTS_NAMES; i++) {
        size_t n = strlen(HOSTS_NAMES[i]);
        if (b.len >= n && memcmp(b.data, HOSTS_NAMES[i], n) == 0 && n < size) {
            strcpy(name, HOSTS_NAMES[i]);
            free(b.data);
            return true;
        }
    }
    free(b.data);
    strcpy(name, "emummc.txt"); // unreadable state: still let "volver" restore the backup
    return true;
}

static size_t collect(char *p, size_t size, size_t n, void *user) {
    Buf *b = user;
    size_t add = size * n;
    if (b->len + add > 64 * 1024) // a hosts file is a few hundred bytes
        return 0;
    unsigned char *grown = realloc(b->data, b->len + add + 1);
    if (!grown)
        return 0;
    memcpy(grown + b->len, p, add);
    b->data = grown;
    b->len += add;
    b->data[b->len] = 0;
    return add;
}

// Every line must be empty, a comment, or "<IPv4> <name>": nothing else goes into the hosts file.
static bool hosts_look_right(const Buf *b) {
    if (b->len == 0 || strlen((const char *)b->data) != b->len)
        return false;
    const char *line = (const char *)b->data;
    while (*line) {
        if (*line != '\n' && *line != '\r' && *line != '#' && (*line < '0' || *line > '9'))
            return false;
        const char *next = strchr(line, '\n');
        line = next ? next + 1 : line + strlen(line);
    }
    return true;
}

static bool download_hosts(Buf *out) {
    if (!write_file(CA_FILE, LANTERNA_CA_PEM, sizeof LANTERNA_CA_PEM - 1)) {
        say("FALLO\nNo se pudo escribir %s.\n", CA_FILE);
        return false;
    }
    CURL *c = curl_easy_init();
    if (!c) {
        say("FALLO\nNo se pudo iniciar la descarga.\n");
        return false;
    }
    struct curl_slist *resolve = curl_slist_append(NULL, "api.lanterna.test:443:" SERVER_IP);
    curl_easy_setopt(c, CURLOPT_URL, HOSTS_URL);
    curl_easy_setopt(c, CURLOPT_RESOLVE, resolve);
    curl_easy_setopt(c, CURLOPT_CAINFO, CA_FILE); // only the Lanterna CA vouches for this server
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "preterna/" VERSION);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, collect);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, out);
    CURLcode r = curl_easy_perform(c);
    curl_slist_free_all(resolve);
    curl_easy_cleanup(c);
    if (r != CURLE_OK) {
        say("FALLO\n%s\n\nRevisa que la consola tenga internet y que creaste tu cuenta (o\n"
            "autorizaste tu IP) en " PAGE_URL " desde esta misma red:\n"
            "el servidor solo atiende IPs autorizadas.\n",
            curl_easy_strerror(r));
        return false;
    }
    if (!hosts_look_right(out)) {
        say("FALLO\nLo que llego del servidor no parece una lista de hosts. No se cambio nada.\n");
        return false;
    }
    return true;
}

// This console's own CA store, plus the Lanterna CA (and its EV fingerprint, if the file exists).
static bool build_certstore(Buf *trusted, Buf *fps) {
    Result rc = romfsMountFromDataArchive(CERTSTORE_ID, NcmStorageId_BuiltInSystem, "certstore");
    if (R_FAILED(rc)) {
        say("FALLO\nNo se pudo leer el CertStore de la consola (0x%x).\n", rc);
        return false;
    }
    Buf t0 = {0}, f0 = {0};
    bool ok = read_file("certstore:/ssl_TrustedCerts.bdf", &t0);
    bool have_fps = read_file("certstore:/ssl_CaFingerprints.bdf", &f0);
    romfsUnmount("certstore");
    int added;
    if (ok)
        trusted->data = bdf_add_ca(t0.data, t0.len, LANTERNA_CA_DER, sizeof LANTERNA_CA_DER,
                                   &trusted->len, &added);
    if (have_fps) {
        unsigned char sha[SHA256_HASH_SIZE];
        sha256CalculateHash(sha, LANTERNA_CA_DER, sizeof LANTERNA_CA_DER);
        fps->data = bdf_add_fingerprint(f0.data, f0.len, sha, &fps->len, &added);
    }
    free(t0.data);
    free(f0.data);
    if (!trusted->data || (have_fps && !fps->data)) {
        say("FALLO\nNo se pudo leer o entender el CertStore de esta consola. No se cambio nada.\n");
        return false;
    }
    return true;
}

static bool move(const char *from, const char *to) {
    if (rename(from, to) == 0)
        return true;
    say("\nNo se pudo mover %s -> %s (%s).\n", from, to, strerror(errno));
    return false;
}

// Moves done by back_up(), so a failure halfway can put everything back.
static char moved[16][2][512];
static int n_moved;

static bool move_logged(const char *from, const char *to) {
    if (n_moved == 16 || !move(from, to))
        return false;
    snprintf(moved[n_moved][0], 512, "%s", from);
    snprintf(moved[n_moved][1], 512, "%s", to);
    n_moved++;
    return true;
}

static void undo_moves(void) {
    while (n_moved > 0) {
        n_moved--;
        move(moved[n_moved][1], moved[n_moved][0]);
    }
    rmdir(BACKUP_HOSTS);
    rmdir(BACKUP);
}

static bool remove_known_certstore(void) {
    char path[256];
    for (size_t i = 0; i < sizeof CS_FILES / sizeof *CS_FILES; i++) {
        snprintf(path, sizeof path, CS_ROMFS "/%s", CS_FILES[i]);
        remove(path);
    }
    rmdir(CS_ROMFS);
    return rmdir(CS_DIR) == 0; // fails if something else lives there: then it is left alone
}

// What was there before goes to the backup. Files that already are Lanterna's (the old manual
// kit) are dropped instead, so that "volver" really ends in Nintendo mode. All or nothing: on a
// failure the moves are undone (see activate).
static bool back_up(const char *target, bool emummc, const Buf *hosts) {
    char path[512], dest[512];
    n_moved = 0;
    mkdir_ok(BACKUP);
    mkdir_ok(BACKUP_HOSTS);
    for (size_t i = 0; i < sizeof HOSTS_NAMES / sizeof *HOSTS_NAMES; i++) {
        snprintf(path, sizeof path, HOSTS_DIR "/%s", HOSTS_NAMES[i]);
        if (same_content(path, hosts))
            remove(path); // Atmosphere writes a fresh default.txt itself if it is missing
    }
    snprintf(path, sizeof path, HOSTS_DIR "/%s", target);
    snprintf(dest, sizeof dest, BACKUP_HOSTS "/%s", target);
    if (exists(path) && !move_logged(path, dest))
        return false;
    if (emummc) { // emummc_XXXX.txt files win over emummc.txt
        DIR *d = opendir(HOSTS_DIR);
        struct dirent *e;
        while (d && (e = readdir(d))) {
            if (strncmp(e->d_name, "emummc_", 7) != 0)
                continue;
            snprintf(path, sizeof path, HOSTS_DIR "/%s", e->d_name);
            snprintf(dest, sizeof dest, BACKUP_HOSTS "/%s", e->d_name);
            if (!move_logged(path, dest)) {
                closedir(d);
                return false;
            }
        }
        if (d)
            closedir(d);
    }
    if (!exists(CS_DIR))
        return true;
    Buf current = {0};
    bool ours = read_file(CS_ROMFS "/ssl_TrustedCerts.bdf", &current) &&
                bdf_has_der(current.data, current.len, LANTERNA_CA_DER, sizeof LANTERNA_CA_DER);
    free(current.data);
    if (ours && remove_known_certstore())
        return true;
    return move_logged(CS_DIR, CS_BACKUP);
}

static void activate(void) {
    char target_buf[32];
    bool emummc = false;
    const char *target = hosts_target(&emummc);
    bool active = read_state(target_buf, sizeof target_buf);
    Buf hosts = {0}, trusted = {0}, fps = {0};
    char path[256];
    mkdir_ok("sdmc:/switch");
    mkdir_ok(BASE);

    say("1. Descargando la lista de servidores... ");
    if (!download_hosts(&hosts))
        goto out;
    say("OK\n");
    if (active) { // already Lanterna: just refresh the hosts file we own
        snprintf(path, sizeof path, HOSTS_DIR "/%s", target_buf);
        if (write_file(path, hosts.data, hosts.len))
            say("\nListo: lista de servidores actualizada. Reinicia la consola.\n");
        else
            say("\nNo se pudo escribir %s.\n", path);
        goto out;
    }
    if (exists(BACKUP)) {
        say("\nYa hay un respaldo anterior en %s.\nRevisalo antes de seguir. No se cambio nada.\n",
            BACKUP);
        goto out;
    }

    say("2. Preparando el almacen de certificados de esta consola... ");
    if (!build_certstore(&trusted, &fps))
        goto out;
    say("OK\n");

    say("3. Guardando tu configuracion actual en %s... ", BACKUP);
    mkdir_ok("sdmc:/atmosphere");
    mkdir_ok(HOSTS_DIR);
    mkdir_ok("sdmc:/atmosphere/contents");
    if (!back_up(target, emummc, &hosts)) {
        undo_moves();
        say("Se deshizo lo movido. No se activo nada.\n");
        goto out;
    }
    say("OK\n");

    // The state goes first, so that "volver" works even if a write below fails.
    write_file(STATE, target, strlen(target));
    say("4. Escribiendo los archivos de Lanterna... ");
    mkdir_ok(CS_DIR);
    mkdir_ok(CS_ROMFS);
    snprintf(path, sizeof path, HOSTS_DIR "/%s", target);
    bool ok = write_file(path, hosts.data, hosts.len);
    for (size_t i = 0; ok && i < 2; i++) { // both TrustedCerts names
        snprintf(path, sizeof path, CS_ROMFS "/%s", CS_FILES[i]);
        ok = write_file(path, trusted.data, trusted.len);
    }
    if (ok && fps.data) {
        snprintf(path, sizeof path, CS_ROMFS "/%s", CS_FILES[2]);
        ok = write_file(path, fps.data, fps.len);
    }
    if (!ok) {
        say("FALLO\nNo se pudo escribir %s. Pulsa Y para dejar todo como estaba.\n", path);
        goto out;
    }
    say("OK\n\nListo: MODO LANTERNA activado (atmosphere/hosts/%s).\n"
        "Reinicia la consola para que se aplique.\n",
        target);
out:
    free(hosts.data);
    free(trusted.data);
    free(fps.data);
}

static void deactivate(void) {
    char target[32], path[512], from[512];
    if (!read_state(target, sizeof target)) {
        say("Esta consola no esta en modo Lanterna (segun esta app). No se cambio nada.\n"
            "Si pusiste los archivos a mano, sigue 'Volver a como estaba' de esa guia.\n");
        return;
    }
    bool ok = true;
    say("1. Quitando la lista de servidores de Lanterna... ");
    snprintf(path, sizeof path, HOSTS_DIR "/%s", target);
    if (exists(path) && remove(path) != 0) {
        say("\nNo se pudo borrar %s.\n", path);
        ok = false;
    }
    DIR *d = opendir(BACKUP_HOSTS);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        if (e->d_name[0] == '.')
            continue;
        snprintf(from, sizeof from, BACKUP_HOSTS "/%s", e->d_name);
        snprintf(path, sizeof path, HOSTS_DIR "/%s", e->d_name);
        if (exists(path)) {
            say("\nNo se restauro %s: ya hay otro con ese nombre.\n", path);
            ok = false;
        } else if (!move(from, path)) {
            ok = false;
        }
    }
    if (d)
        closedir(d);
    if (ok)
        say("OK\n");

    say("2. Quitando la CA de Lanterna del almacen de certificados... ");
    if (exists(CS_DIR) && !remove_known_certstore()) {
        say("\n%s tiene otros archivos; no se toco.\n", CS_DIR);
        ok = false;
    } else if (exists(CS_BACKUP) && !move(CS_BACKUP, CS_DIR)) {
        ok = false;
    } else {
        say("OK\n");
    }

    if (!ok) {
        say("\nQuedaron cosas sin restaurar (ver arriba). Tu respaldo sigue en %s.\n", BACKUP);
        return;
    }
    remove(STATE);
    rmdir(BACKUP_HOSTS);
    rmdir(BACKUP);
    say("\nListo: MODO NINTENDO. Reinicia la consola para que se aplique.\n");
}

static void menu(void) {
    char name[32];
    bool emummc = false;
    hosts_target(&emummc);
    bool active = read_state(name, sizeof name);
    say("\n======================================================\n"
        " Preterna " VERSION "  -  modo de red de esta consola\n"
        "======================================================\n"
        " Estado:   %s\n"
        " Arranque: %s\n\n"
        " A  %s\n"
        " Y  Volver a modo Nintendo (deja todo como estaba)\n"
        " +  Salir\n\n"
        " Antes de activar, crea tu cuenta en " PAGE_URL "\n"
        " desde esta misma red. Los cambios se aplican al reiniciar.\n",
        active ? "MODO LANTERNA" : "MODO NINTENDO", emummc ? "emuMMC" : "sysMMC",
        active ? "Actualizar la lista de servidores" : "Activar modo Lanterna");
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    socketInitializeDefault();
    curl_global_init(CURL_GLOBAL_DEFAULT);

    menu();
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        if (down & HidNpadButton_Plus)
            break;
        if (down & (HidNpadButton_A | HidNpadButton_Y)) {
            consoleClear();
            if (down & HidNpadButton_A)
                activate();
            else
                deactivate();
            menu();
        }
        consoleUpdate(NULL);
    }

    curl_global_cleanup();
    socketExit();
    consoleExit(NULL);
    return 0;
}
