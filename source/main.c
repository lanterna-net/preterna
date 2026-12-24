// Preterna: switches this console from Nintendo mode to Lanterna mode, and back.
//
// Lanterna mode is four things on the SD, all read by Atmosphere when the console boots:
//   1. atmosphere/hosts/<emummc|sysmmc>.txt: Nintendo's server names point to Lanterna's server.
//      Downloaded from the server itself, over TLS checked against the Lanterna CA only, after
//      a first line that keeps every other Nintendo name inside the console (hosts.h).
//   2. atmosphere/contents/0100000000000800/romfs/: this console's own CA store plus the
//      Lanterna CA. Built here from the console's own system data, so no Nintendo file is
//      ever downloaded or shared.
//   3. atmosphere/nro_patches/preterna-navegador/: the console's browser accepts the page that
//      links the account. It cannot be given a CA, so its check goes off (navegador.h).
//   4. atmosphere/exefs_patches/preterna-certificados/: the ssl module accepts the server. Atmosphere
//      does not hand it the store of point 2, so its check goes off too (certificados.h).
// If SSBU Online Deluxe is installed, its plugin is also told that Lanterna is a server where it may
// work in Quickplay (put_deluxe, deluxe.h). The app offers to install or update that mod, and has a
// menu for it and its overclock (deluxe_mod.h).
// Whatever was there before is moved to sdmc:/switch/preterna/respaldo and put back by "volver".
// In Lanterna mode the app asks the ssl module itself whether it trusts the server (check_trust).
// It also sets the flag other players see in Mario Kart 8 Deluxe (set_flag, bandera.h), and
// replaces itself with a newer release from GitHub when the user says yes (offer_update,
// install_update).
#include <arpa/inet.h>
#include <curl/curl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <switch.h>
#include <unistd.h>

#include "bandera.h"
#include "bold_ttf.h"
#include "ca_lanterna.h"
#include "certificados.h"
#include "certstore.h"
#include "deluxe.h"
#include "deluxe_mod.h"
#include "farol_rgba.h"
#include "hosts.h"
#include "llama_rgba.h"
#include "navegador.h"
#include "nucleo_rgba.h"
#include "preterna.h"
#include "regular_ttf.h"
#include "semibold_ttf.h"
#include "ui.h"
#include "update.h"

#define HOSTS_URL "https://api.lanterna.test/switch/hosts.txt"
#define CHECK_HOST "dauth-lp1.ndas.srv.nintendo.net" // every online session starts here
#define RELEASE "https://github.com/lanterna-net/preterna/releases/download/latest/"

#define BASE "sdmc:/switch/preterna"
#define STATE BASE "/activo.txt" // exists = Lanterna mode; holds the hosts file name we wrote
#define HOSTS_DIR "sdmc:/atmosphere/hosts"
#define EXOSPHERE_EMUMMC_TYPE ((SplConfigItem)65007) // Atmosphere's spl extension
#define CA_FILE BASE "/ca-lanterna.pem"
#define BACKUP BASE "/respaldo"
#define BACKUP_HOSTS BACKUP "/hosts"
#define CS_DIR "sdmc:/atmosphere/contents/0100000000000800"
#define CS_ROMFS CS_DIR "/romfs"
#define CS_BACKUP BACKUP "/0100000000000800"
#define CERTSTORE_ID 0x0100000000000800ULL
#define FLAG_PARENT "sdmc:/atmosphere/exefs_patches"
#define FLAG_DIR FLAG_PARENT "/preterna-bandera"
#define FLAG_FILE FLAG_DIR "/" FLAG_BUILD ".ips"
#define BROWSER_PARENT "sdmc:/atmosphere/nro_patches"
#define BROWSER_DIR BROWSER_PARENT "/preterna-navegador"
#define SSL_DIR FLAG_PARENT "/preterna-certificados"
#define DELUXE_FILE DELUXE_PLUGINS "/libssbusync.nro"
#define DELUXE_TMP BASE "/libssbusync.tmp" // not next to it: Skyline loads whatever is there
#define DELUXE_OLD BASE "/libssbusync.old"
#define DELUXE_NO BASE "/deluxe-no.txt" // the version of the mod the player said "later" to
#define DELUXE_API "https://api.github.com/repos/saad-script/ssbu-online-deluxe/releases/latest"
#define SMASH_ID 0x01006A800016E000ULL
#define MAX_FILE (8 << 20) // the biggest one is the mod's downloads, 2 MB

// Same names as stack/run/build-certstore.py: the ssl module reads either TrustedCerts file.
static const char *const CS_FILES[] = {"ssl_TrustedCerts.bdf", "ssl_TrustedCerts.Ounce.bdf",
                                       "ssl_CaFingerprints.bdf"};
static const char *const HOSTS_NAMES[] = {"emummc.txt", "sysmmc.txt", "default.txt"};

static Panel panel;        // what the screen shows (ui.h)
static char log_buf[4096]; // what the running action has said so far

// What takes long runs in a thread of its own (work), so that the screen keeps moving. That thread
// changes `panel` and says so with show(); only the main one draws, from its own copy.
static Panel shown;
static char shown_log[sizeof log_buf];
static Mutex shown_lock;

static void show(void) {
    mutexLock(&shown_lock);
    shown = panel;
    memcpy(shown_log, log_buf, sizeof shown_log);
    mutexUnlock(&shown_lock);
}

static void draw(void) {
    static char text[sizeof log_buf];
    static u64 last;
    u64 now = armTicksToNs(armGetSystemTick());
    mutexLock(&shown_lock);
    Panel p = shown;
    memcpy(text, shown_log, sizeof text);
    mutexUnlock(&shown_lock);
    p.log = text;
    float seconds = last ? (now - last) / 1e9f : 0;
    last = now;
    ui_show(&p, seconds < 0.05f ? seconds : 0.05f); // after a pause, go on from where it was
}

static void run_job(void *job) { ((void (*)(void))job)(); }

static void work(void (*job)(void)) {
    Thread t;
    Result rc = threadCreate(&t, run_job, (void *)job, NULL, 256 * 1024, 0x2C, 1); // another core
    if (R_FAILED(rc))
        rc = threadCreate(&t, run_job, (void *)job, NULL, 256 * 1024, 0x2C, -2);
    if (R_SUCCEEDED(rc) && R_FAILED(threadStart(&t))) {
        threadClose(&t);
        rc = MAKERESULT(Module_Libnx, LibnxError_BadInput);
    }
    if (R_FAILED(rc)) {
        job(); // the screen stands still, but it gets done
    } else {
        while (R_FAILED(waitSingleHandle(t.handle, 0)))
            draw();
        threadWaitForExit(&t);
        threadClose(&t);
    }
    show();
}

static void say(const char *fmt, ...) {
    size_t n = strlen(log_buf);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(log_buf + n, sizeof log_buf - n, fmt, ap);
    va_end(ap);
    show();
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
    b->data = malloc(MAX_FILE);
    if (b->data)
        b->len = fread(b->data, 1, MAX_FILE, f);
    bool ok = b->data && !ferror(f) && feof(f);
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

static bool points_to_lanterna(const char *path) {
    Buf b = {0};
    bool yes = read_file(path, &b) && hosts_points_to((const char *)b.data, b.len, SERVER_IP);
    free(b.data);
    return yes;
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
    if (b->len + add > MAX_FILE)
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

// The server's list, with the never-Nintendo floor before it (hosts_compose).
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
    Buf list = {0};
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
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &list);
    CURLcode r = curl_easy_perform(c);
    curl_slist_free_all(resolve);
    curl_easy_cleanup(c);
    bool ok = false;
    if (r != CURLE_OK)
        say("FALLO\n%s\n\nRevisa que la consola tenga internet y que creaste tu cuenta (o "
            "entraste en ella) en " PAGE_URL " desde esta misma red.\n",
            curl_easy_strerror(r));
    else if (!hosts_look_right(&list))
        say("FALLO\nLo que llegó del servidor no parece una lista de hosts. No se cambió nada.\n");
    else if (!(out->data = (unsigned char *)hosts_compose((const char *)list.data, list.len,
                                                          &out->len)))
        say("FALLO\nNo hay memoria para la lista de servidores.\n");
    else
        ok = true;
    free(list.data);
    return ok;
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
    // With an override in CS_DIR, Atmosphere served it through LayeredFS and keeps that folder's
    // romfs_metadata.bin open until it frees the unused storage, up to ~1 s later (its fs.mitm
    // finalizer runs every 500 ms). Until then the folder cannot be moved or emptied.
    if (exists(CS_DIR))
        svcSleepThread(2000000000ULL);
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
        say("FALLO\nNo se pudo leer o entender el CertStore de esta consola. No se cambió nada.\n");
        return false;
    }
    return true;
}

static bool move(const char *from, const char *to) {
    if (rename(from, to) == 0)
        return true;
    Result rc = fsdevGetLastResult(); // libnx calls most FS errors "I/O error": show the real one
    say("\nNo se pudo mover %s -> %s (%s, %04u-%04u).\n", from, to, strerror(errno),
        2000 + R_MODULE(rc), R_DESCRIPTION(rc));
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
    remove(CS_DIR "/romfs_metadata.bin"); // Atmosphere's cache of that override, rebuilt when needed
    return rmdir(CS_DIR) == 0; // fails if something else lives there: then it is left alone
}

static void remove_flag(void) {
    remove(FLAG_FILE);
    rmdir(FLAG_DIR);
}

static void remove_patches(void) {
    char path[256];
    for (size_t i = 0; i < N_BROWSER_PATCHES; i++) {
        snprintf(path, sizeof path, BROWSER_DIR "/%s.ips", BROWSER_PATCHES[i].build);
        remove(path);
    }
    rmdir(BROWSER_DIR);
    for (size_t i = 0; i < N_SSL_PATCHES; i++) {
        snprintf(path, sizeof path, SSL_DIR "/%s.ips", SSL_PATCHES[i].build);
        remove(path);
    }
    rmdir(SSL_DIR);
}

// Writes one patch if it is missing or different. False: it could not be written.
static bool put_patch(const char *dir, const char *build, const unsigned char *ips, size_t len,
                      bool *changed) {
    char path[256];
    Buf now = {0};
    snprintf(path, sizeof path, "%s/%s.ips", dir, build);
    bool same = read_file(path, &now) && now.len == len && memcmp(now.data, ips, len) == 0;
    free(now.data);
    if (same)
        return true;
    if (!write_file(path, ips, len)) {
        remove(path); // never half a patch
        return false;
    }
    *changed = true;
    return true;
}

static bool put_patches(bool *changed) {
    unsigned char browser[BROWSER_IPS_SIZE], ssl[SSL_IPS_SIZE];
    bool ok = true;
    *changed = false;
    mkdir_ok(BROWSER_PARENT);
    mkdir_ok(BROWSER_DIR);
    for (size_t i = 0; ok && i < N_BROWSER_PATCHES; i++) {
        browser_ips(BROWSER_PATCHES[i].at, browser);
        ok = put_patch(BROWSER_DIR, BROWSER_PATCHES[i].build, browser, sizeof browser, changed);
    }
    mkdir_ok(FLAG_PARENT);
    mkdir_ok(SSL_DIR);
    for (size_t i = 0; ok && i < N_SSL_PATCHES; i++) {
        ssl_ips(SSL_PATCHES[i].at, ssl);
        ok = put_patch(SSL_DIR, SSL_PATCHES[i].build, ssl, sizeof ssl, changed);
    }
    return ok;
}

// Points the Online Deluxe plugin to Lanterna, or back to how it came. Done again every time the app
// opens, so a newer plugin copied later is adapted too. The original is moved aside until the new one
// is in place: whatever fails, the player still has a whole plugin.
static void put_deluxe(bool lanterna) {
    static const unsigned char theirs[4] = {DELUXE_NEXTENDO}, ours[4] = {DELUXE_LANTERNA};
    Buf b = {0};
    panel.deluxe = NULL;
    if (!exists(DELUXE_FILE) && exists(DELUXE_OLD)) // cut off halfway the last time
        rename(DELUXE_OLD, DELUXE_FILE);
    if (!exists(DELUXE_FILE))
        return;
    if (!read_file(DELUXE_FILE, &b)) {
        panel.deluxe = "No se pudo leer";
        return;
    }
    const unsigned char *to = lanterna ? ours : theirs, *from = lanterna ? theirs : ours;
    if (deluxe_swap(b.data, b.len, from, to)) {
        remove(DELUXE_OLD);
        bool ok = write_file(DELUXE_TMP, b.data, b.len) && rename(DELUXE_FILE, DELUXE_OLD) == 0;
        if (ok && rename(DELUXE_TMP, DELUXE_FILE) != 0) {
            rename(DELUXE_OLD, DELUXE_FILE);
            ok = false;
        }
        remove(ok ? DELUXE_OLD : DELUXE_TMP);
        panel.deluxe = ok ? DELUXE_READY : "Cierra Smash y abre Preterna otra vez";
    } else {
        panel.deluxe = deluxe_swap(b.data, b.len, to, from) ? DELUXE_READY
                                                            : "Versión desconocida: solo sirve en arenas";
    }
    free(b.data);
}

// What was there before goes to the backup, and nothing is deleted: on a failure the moves are
// undone (see activate) and every hosts file is as it was. A hosts file that already sends names to
// Lanterna (the old manual kit, or one set up by hand) stays out of the backup and is overwritten
// once the backup is done, so that "volver" really ends in Nintendo mode.
static bool back_up(const char *target, bool emummc) {
    char path[512], dest[512];
    n_moved = 0;
    mkdir_ok(BACKUP);
    mkdir_ok(BACKUP_HOSTS);
    snprintf(path, sizeof path, HOSTS_DIR "/%s", target);
    snprintf(dest, sizeof dest, BACKUP_HOSTS "/%s", target);
    if (exists(path) && !points_to_lanterna(path) && !move_logged(path, dest))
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

static bool activate(void) {
    char target_buf[32];
    bool emummc = false, ok = false;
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
        ok = write_file(path, hosts.data, hosts.len);
        if (ok)
            say("\nListo: lista de servidores actualizada.\n");
        else
            say("\nNo se pudo escribir %s.\n", path);
        goto out;
    }
    if (exists(BACKUP)) {
        say("\nYa hay un respaldo anterior en %s.\nRevísalo antes de seguir. No se cambió nada.\n",
            BACKUP);
        goto out;
    }

    say("2. Preparando el almacén de certificados de esta consola... ");
    if (!build_certstore(&trusted, &fps))
        goto out;
    say("OK\n");

    say("3. Guardando tu configuración actual en %s... ", BACKUP);
    mkdir_ok("sdmc:/atmosphere");
    mkdir_ok(HOSTS_DIR);
    mkdir_ok("sdmc:/atmosphere/contents");
    if (!back_up(target, emummc)) {
        undo_moves();
        say("Se deshizo lo movido. No se activó nada.\n");
        goto out;
    }
    say("OK\n");

    // The state goes first, so that "volver" works even if a write below fails.
    write_file(STATE, target, strlen(target));
    say("4. Escribiendo los archivos de Lanterna... ");
    mkdir_ok(CS_DIR);
    mkdir_ok(CS_ROMFS);
    snprintf(path, sizeof path, HOSTS_DIR "/%s", target);
    ok = write_file(path, hosts.data, hosts.len);
    for (size_t i = 0; ok && i < 2; i++) { // both TrustedCerts names
        snprintf(path, sizeof path, CS_ROMFS "/%s", CS_FILES[i]);
        ok = write_file(path, trusted.data, trusted.len);
    }
    if (ok && fps.data) {
        snprintf(path, sizeof path, CS_ROMFS "/%s", CS_FILES[2]);
        ok = write_file(path, fps.data, fps.len);
    }
    if (ok) {
        bool changed;
        snprintf(path, sizeof path, "los parches de sdmc:/atmosphere");
        ok = put_patches(&changed);
    }
    if (!ok) {
        say("FALLO\nNo se pudo escribir %s. Elige «Volver a Nintendo» para dejar todo como estaba.\n", path);
        goto out;
    }
    say("OK\n\nListo: modo Lanterna activado (atmosphere/hosts/%s).\n", target);
out:
    free(hosts.data);
    free(trusted.data);
    free(fps.data);
    return ok;
}

static bool deactivate(void) {
    char target[32], path[512], from[512];
    if (!read_state(target, sizeof target)) {
        say("Esta consola no está en modo Lanterna (según esta app). No se cambió nada.\n");
        return false;
    }
    bool ok = true;
    remove_flag();
    remove_patches();
    put_deluxe(false);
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
            say("\nNo se restauró %s: ya hay otro con ese nombre.\n", path);
            ok = false;
        } else if (!move(from, path)) {
            ok = false;
        }
    }
    if (d)
        closedir(d);
    snprintf(path, sizeof path, HOSTS_DIR "/%s", target);
    // Nothing of yours to put back: with Atmosphere this console still never talks to Nintendo.
    if (ok && !exists(path) &&
        !write_file(path, HOSTS_NINTENDO_BLOCKED, sizeof HOSTS_NINTENDO_BLOCKED - 1)) {
        say("\nNo se pudo escribir %s.\n", path);
        ok = false;
    }
    if (ok)
        say("OK\n");

    say("2. Quitando la CA de Lanterna del almacén de certificados... ");
    if (exists(CS_DIR) && !remove_known_certstore()) {
        say("\n%s tiene otros archivos; no se tocó.\n", CS_DIR);
        ok = false;
    } else if (exists(CS_BACKUP) && !move(CS_BACKUP, CS_DIR)) {
        ok = false;
    } else {
        say("OK\n");
    }

    if (!ok) {
        say("\nQuedaron cosas sin restaurar (ver arriba). Tu respaldo sigue en %s.\n", BACKUP);
        return false;
    }
    remove(STATE);
    rmdir(BACKUP_HOSTS);
    rmdir(BACKUP);
    say("\nListo: modo Nintendo.\n");
    return true;
}

static char code[16]; // "2123-0207": how the console shows a Result

static void set_code(Result rc) {
    snprintf(code, sizeof code, "%04u-%04u", 2000 + R_MODULE(rc), R_DESCRIPTION(rc));
    panel.code = code;
}

// Asks this console's own ssl module, the one games and accounts use, to check the server's
// certificate the way they do. That decides whether Lanterna works here, whatever made this
// console trust the Lanterna CA (or not).
static Check check_trust(void) {
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(443)};
    struct timeval wait = {.tv_sec = 8};
    int fd = socket(AF_INET, SOCK_STREAM, 0), err = 1;
    socklen_t len = sizeof err;
    struct pollfd p = {.fd = fd, .events = POLLOUT};
    inet_pton(AF_INET, SERVER_IP, &addr.sin_addr);
    fcntl(fd, F_SETFL, O_NONBLOCK); // connect with a time limit
    bool up = fd >= 0 &&
              (connect(fd, (struct sockaddr *)&addr, sizeof addr) == 0 || errno == EINPROGRESS) &&
              poll(&p, 1, 8000) == 1 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 &&
              err == 0;
    Check result = CHECK_NO_SERVER;
    panel.code = NULL;
    if (up) {
        fcntl(fd, F_SETFL, 0);
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof wait);
        Result rc = sslInitialize(1);
        if (R_SUCCEEDED(rc)) {
            SslContext ctx;
            rc = sslCreateContext(&ctx, SslVersion_Auto);
            if (R_SUCCEEDED(rc)) {
                SslConnection conn;
                rc = sslContextCreateConnection(&ctx, &conn);
                if (R_SUCCEEDED(rc)) {
                    int out = -1;
                    // The socket stays ours and is closed once, below.
                    rc = sslConnectionSetOption(&conn, SslOptionType_DoNotCloseSocket, true);
                    if (R_SUCCEEDED(rc) &&
                        (out = socketSslConnectionSetSocketDescriptor(&conn, fd)) == -1 &&
                        errno != ENOENT)
                        rc = MAKERESULT(Module_Libnx, LibnxError_BadInput);
                    if (R_SUCCEEDED(rc))
                        rc = sslConnectionSetHostName(&conn, CHECK_HOST, strlen(CHECK_HOST));
                    if (R_SUCCEEDED(rc))
                        rc = sslConnectionDoHandshake(&conn, NULL, NULL, NULL, 0);
                    Result verify = R_FAILED(rc) ? sslConnectionGetVerifyCertError(&conn) : 0;
                    if (R_SUCCEEDED(rc)) {
                        result = CHECK_OK;
                    } else if (R_FAILED(verify)) {
                        result = CHECK_UNTRUSTED;
                        rc = verify;
                    }
                    if (out >= 0)
                        close(out);
                    sslConnectionClose(&conn);
                }
                sslContextClose(&ctx);
            }
            sslExit();
        }
        if (R_FAILED(rc))
            set_code(rc);
    }
    if (fd >= 0)
        close(fd);
    return result;
}

static void run_check(void) {
    panel.check = CHECK_PENDING;
    show();
    panel.check = check_trust();
    show();
}

static void read_mode(void) {
    char name[32];
    hosts_target(&panel.emummc);
    panel.active = read_state(name, sizeof name);
    Buf ips = {0};
    panel.flag = read_file(FLAG_FILE, &ips) ? flag_country(ips.data, ips.len) : -1;
    free(ips.data);
}

// The flag chosen in the list (panel.pick), or none: then the game uses the account's country.
static void set_flag(void) {
    unsigned char ips[FLAG_IPS_SIZE];
    bool ok = true;
    log_buf[0] = 0;
    panel.picking = panel.failed = false;
    panel.note = NULL;
    remove_flag();
    if (panel.pick >= 0) {
        flag_ips(COUNTRIES[panel.pick].code, ips);
        mkdir_ok(FLAG_PARENT);
        mkdir_ok(FLAG_DIR);
        ok = write_file(FLAG_FILE, ips, sizeof ips);
        if (!ok)
            remove_flag(); // never half a patch
    }
    read_mode();
    if (ok && panel.flag == panel.pick) {
        static char title[96];
        snprintf(title, sizeof title, "Bandera: %s",
                 panel.pick < 0 ? "la de tu cuenta" : COUNTRIES[panel.pick].name);
        panel.note = title;
        say("Cierra Mario Kart 8 Deluxe si lo tienes abierto y vuelve a entrar. No hace falta "
            "reiniciar la consola. Solo funciona con la versión 4.0.1 del juego.%s\n",
            panel.done ? "\n\nSigue pendiente reiniciar por el cambio anterior." : "");
    } else {
        panel.failed = true;
        say("No se pudo guardar la bandera en la SD. Revisa que tenga espacio libre.\n");
    }
    show();
}

// The next row up or down that can be chosen, or the same one.
static void move_row(u64 buttons, int *row, int n, bool (*can)(const Panel *, int)) {
    int by = (buttons & HidNpadButton_AnyDown) ? 1 : (buttons & HidNpadButton_AnyUp) ? -1 : 0;
    int to = *row + by;
    while (to >= 0 && to < n && !can(&panel, to))
        to += by;
    if (by && to >= 0 && to < n) {
        *row = to;
        show();
    }
}

// In a question, left and right choose a button. A on the second one is the same as B.
static u64 answer(u64 down, u64 moved) {
    bool no = (moved & HidNpadButton_AnyRight) ? true
              : (moved & HidNpadButton_AnyLeft) ? false
                                                : panel.no;
    if (no != panel.no) {
        panel.no = no;
        show();
    }
    if (!(down & (HidNpadButton_A | HidNpadButton_B)))
        return 0;
    panel.no = false;
    return (down & HidNpadButton_B) || no ? HidNpadButton_B : HidNpadButton_A;
}

static void move_pick(u64 buttons) {
    int by = (buttons & HidNpadButton_AnyDown)    ? 1
             : (buttons & HidNpadButton_AnyUp)    ? -1
             : (buttons & HidNpadButton_AnyRight) ? PICK_ROWS
             : (buttons & HidNpadButton_AnyLeft)  ? -PICK_ROWS
                                                  : 0;
    int to = panel.pick + by;
    to = to < -1 ? -1 : to >= N_COUNTRIES ? N_COUNTRIES - 1 : to;
    if (to != panel.pick) {
        panel.pick = to;
        show();
    }
}

static char self_path[256]; // this .nro on the SD, or empty: then it cannot replace itself
static char new_version[16];
static unsigned char new_sha[SHA256_HASH_SIZE];

// GitHub is checked against the console's own CA store. Never follows a link out of https.
static CURL *github(const char *url, long timeout) {
    CURL *c = curl_easy_init();
    if (c) {
        curl_easy_setopt(c, CURLOPT_URL, url);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
        curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
        curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
        curl_easy_setopt(c, CURLOPT_PROTOCOLS, (long)CURLPROTO_HTTPS);
        curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, (long)CURLPROTO_HTTPS);
        curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 5L);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, timeout);
        curl_easy_setopt(c, CURLOPT_USERAGENT, "preterna/" VERSION);
    }
    return c;
}

// At start: is there a newer release? Without internet or an answer, the app just goes on.
static void offer_update(const char *self) {
    size_t n = self ? strlen(self) : 0;
    if (n < 10 || n >= sizeof self_path - 4 || strncmp(self, "sdmc:/", 6) != 0 ||
        strcmp(self + n - 4, ".nro") != 0 || !exists(self))
        return;
    strcpy(self_path, self);
    Buf text = {0};
    CURL *c = github(RELEASE "version.txt", 10);
    if (!c)
        return;
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, collect);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &text);
    if (curl_easy_perform(c) == CURLE_OK && text.data &&
        update_newer((const char *)text.data, VERSION, new_version, new_sha)) {
        panel.update = new_version;
        show();
    }
    curl_easy_cleanup(c);
    free(text.data);
}

typedef struct {
    FILE *f;
    Sha256Context sha;
} Download;

static size_t save(char *p, size_t size, size_t n, void *user) {
    Download *d = user;
    sha256ContextUpdate(&d->sha, p, size * n);
    return fwrite(p, 1, size * n, d->f);
}

static int progress(void *user, curl_off_t total, curl_off_t now, curl_off_t ut, curl_off_t un) {
    const int *file = user; // which one, and of how many
    (void)ut, (void)un;
    panel.progress = (file[0] + (total > 0 ? (float)now / total : 0)) / file[1];
    show();
    return 0;
}

static void watch(CURL *c, int *file) {
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, file);
}

static bool reopen; // the app was updated: close this one, the new one opens

// Downloads next to this .nro and swaps them only once the SHA-256 matches.
static void install_update(void) {
    char fresh[sizeof self_path + 4], old[sizeof self_path + 4];
    unsigned char sha[SHA256_HASH_SIZE];
    Download d = {0};
    int file[2] = {0, 1};
    bool ok = false;
    snprintf(fresh, sizeof fresh, "%s.new", self_path);
    snprintf(old, sizeof old, "%s.old", self_path);
    log_buf[0] = 0;
    panel.update = NULL;
    panel.failed = false;
    panel.busy = "Actualizando Preterna…";
    say("Descargando de GitHub");
    show();
    CURL *c = github(RELEASE "preterna.nro", 600);
    d.f = fopen(fresh, "wb");
    if (c && d.f) {
        sha256ContextCreate(&d.sha);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, save);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &d);
        watch(c, file);
        CURLcode r = curl_easy_perform(c);
        sha256ContextGetHash(&d.sha, sha);
        if (r != CURLE_OK)
            say("\n%s\n", curl_easy_strerror(r));
        else if (memcmp(sha, new_sha, sizeof sha) != 0)
            say("\nLo descargado no coincide con la versión publicada. Prueba más tarde.\n");
        else
            ok = true;
    } else {
        say("No se pudo crear %s.\n", fresh);
    }
    if (d.f && fclose(d.f) != 0)
        ok = false;
    if (c)
        curl_easy_cleanup(c);
    if (ok) {
        remove(old); // left by an update that was cut short
        ok = move(self_path, old);
        if (ok && !move(fresh, self_path)) {
            move(old, self_path);
            ok = false;
        }
    }
    remove(ok ? old : fresh);
    panel.busy = NULL;
    panel.progress = -1;
    reopen = ok && envHasNextLoad() && R_SUCCEEDED(envSetNextLoad(self_path, self_path));
    if (reopen)
        return;
    if (ok) {
        panel.note = "Preterna actualizada";
        snprintf(log_buf, sizeof log_buf, "Sal y vuelve a abrir la app para usar la versión %s.",
                 new_version);
    } else {
        panel.failed = true;
        say("Sigues con la versión " VERSION ".\n");
    }
    show();
}

static unsigned char mod_sha[SHA256_HASH_SIZE]; // of the mod's latest version, if mod_tag is set
static char mod_tag[16];

static void read_mod(void) {
    unsigned char sha[SHA256_HASH_SIZE];
    Buf b = {0};
    panel.overclock = overclock_is_on();
    panel.mod_version = mod_tag;
    panel.mod = MOD_NONE;
    if (!exists(DELUXE_PLUGINS "/" DELUXE_PLUGIN))
        return;
    panel.mod = MOD_HERE;
    if (mod_tag[0] && read_file(DELUXE_PLUGINS "/" DELUXE_PLUGIN, &b)) {
        sha256CalculateHash(sha, b.data, b.len);
        panel.mod = memcmp(sha, mod_sha, sizeof sha) == 0 ? MOD_LATEST : MOD_OLD;
    }
    free(b.data);
}

static bool have_smash(void) {
    bool have = false;
    if (R_FAILED(nsInitialize()))
        return false;
    if (R_FAILED(nsIsAnyApplicationEntityInstalled(SMASH_ID, &have)))
        have = false;
    nsExit();
    return have;
}

// At start: is the mod missing or old? Asked once per version; without an answer from GitHub, never.
static void offer_mod(void) {
    Buf text = {0}, no = {0};
    CURL *c = github(DELUXE_API, 10);
    if (c) {
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, collect);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &text);
        if (curl_easy_perform(c) != CURLE_OK || !text.data ||
            !deluxe_latest((const char *)text.data, mod_tag, mod_sha))
            mod_tag[0] = 0;
        curl_easy_cleanup(c);
    }
    free(text.data);
    read_mod();
    bool said_no = read_file(DELUXE_NO, &no) && no.len == strlen(mod_tag) &&
                   memcmp(no.data, mod_tag, no.len) == 0;
    free(no.data);
    panel.ask_mod = mod_tag[0] && !said_no &&
                    (panel.mod == MOD_OLD || (panel.mod == MOD_NONE && have_smash()));
    show();
}

// Switches to Lanterna (or refreshes its list), or back to Nintendo. Then: restart now?
static void run(bool lanterna) {
    bool was_active = panel.active;
    log_buf[0] = 0;
    panel.failed = false;
    panel.done = NULL;
    panel.note = NULL;
    panel.busy = !lanterna ? "Volviendo a Nintendo…"
                 : was_active ? "Actualizando los servidores…"
                              : "Cambiando a Lanterna…";
    show();
    bool ok = lanterna ? activate() : deactivate();
    if (ok && lanterna)
        put_deluxe(true);
    if (ok && lanterna && !was_active)
        offer_mod();
    panel.busy = NULL;
    panel.row = DO_SERVERS;
    read_mode();
    if (ok) {
        panel.done = !lanterna ? "Modo Nintendo restaurado"
                     : was_active ? "Servidores actualizados"
                                  : "Modo Lanterna activado";
        panel.asking = true;
    } else {
        panel.failed = true;
    }
    show();
}

static void to_lanterna(void) { run(true); }
static void to_nintendo(void) { run(false); }

static void start_mod(const char *busy) {
    log_buf[0] = 0;
    panel.failed = panel.mod_menu = panel.ask_mod = panel.ask_overclock = false;
    panel.note = NULL;
    panel.busy = busy;
    show();
}

static void end_mod(const char *error, const char *done) {
    panel.busy = NULL;
    panel.progress = -1;
    log_buf[0] = 0;
    read_mod();
    put_deluxe(true);
    if (error) {
        panel.failed = true;
        panel.asking = false; // so that this can be read
        say("%s%s\n", error, panel.done ? "\n\nSigue pendiente reiniciar por el cambio anterior." : "");
    } else {
        panel.done = done;
        panel.asking = true;
    }
    show();
}

// Each "owner/repo/..." of GitHub into memory. What went wrong, or NULL.
static const char *fetch(const char *const *files, int n, Buf *out) {
    static char error[160];
    char url[256];
    int file[2] = {0, n};
    for (int i = 0; i < n; i++) {
        snprintf(log_buf, sizeof log_buf, "Descargando de GitHub: %d de %d", i + 1, n);
        show();
        snprintf(url, sizeof url, "https://github.com/%s", files[i]);
        CURL *c = github(url, 300);
        CURLcode r = CURLE_FAILED_INIT;
        if (c) {
            curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, collect);
            curl_easy_setopt(c, CURLOPT_WRITEDATA, &out[i]);
            file[0] = i;
            watch(c, file);
            r = curl_easy_perform(c);
            curl_easy_cleanup(c);
        }
        if (r != CURLE_OK) {
            snprintf(error, sizeof error, "No se pudo descargar (%s). No se cambió nada.",
                     curl_easy_strerror(r));
            return error;
        }
    }
    snprintf(log_buf, sizeof log_buf, "Copiando a la SD…");
    show();
    return NULL;
}

static void install_mod(void) {
    Buf files[N_DELUXE_DOWNLOADS] = {0};
    bool had = panel.mod != MOD_NONE;
    start_mod(had ? "Actualizando Online Deluxe…" : "Instalando Online Deluxe…");
    const char *error = fetch(DELUXE_DOWNLOADS, N_DELUXE_DOWNLOADS, files);
    if (!error)
        error = deluxe_install(files);
    for (int i = 0; i < N_DELUXE_DOWNLOADS; i++)
        free(files[i].data);
    end_mod(error, had ? "Online Deluxe actualizado" : "Online Deluxe instalado");
}

static void switch_overclock(void) {
    bool on = !panel.overclock;
    Buf files[N_OVERCLOCK_DOWNLOADS] = {0};
    start_mod(on ? "Activando el overclock…" : "Apagando el overclock…");
    const char *error = on ? overclock_blocked() : overclock_off();
    if (on && !error)
        error = fetch(OVERCLOCK_DOWNLOADS, N_OVERCLOCK_DOWNLOADS, files);
    if (on && !error)
        error = overclock_on(files);
    for (int i = 0; i < N_OVERCLOCK_DOWNLOADS; i++)
        free(files[i].data);
    end_mod(error, on ? "Overclock activado" : "Overclock apagado");
}

static void uninstall_mod(void) {
    start_mod("Desinstalando Online Deluxe…");
    const char *error = deluxe_uninstall();
    if (!error)
        write_file(DELUXE_NO, mod_tag, strlen(mod_tag)); // do not offer it again right away
    end_mod(error, "Online Deluxe desinstalado");
}

static void restart_console(void) {
    Result rc = spsmInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = spsmShutdown(true); // the same restart as the power menu's
        spsmExit();
    }
    panel.asking = false;
    if (R_SUCCEEDED(rc)) {
        panel.busy = "Reiniciando…";
    } else {
        set_code(rc);
        panel.failed = true;
        snprintf(log_buf, sizeof log_buf,
                 "No se pudo reiniciar (%s). Los cambios ya están guardados: reinicia desde el "
                 "menú de encendido.",
                 code);
    }
    show();
}

static const char *self; // argv[0]

static void start(void) {
    if (panel.active) {
        // Turned on by a version that did not have all the patches yet: add them now.
        bool changed;
        put_deluxe(true);
        read_mod();
        if (!put_patches(&changed)) {
            panel.failed = true;
            say("No se pudieron escribir los parches en la SD. Revisa que tenga espacio libre.\n");
        }
        run_check();
        if (changed && !panel.failed) {
            panel.done = "Consola preparada para Lanterna";
            panel.asking = true;
        }
    }
    offer_update(self);
    if (panel.active && !panel.update) // a newer app asks for itself
        offer_mod();
    panel.wait = false;
}

int main(int argc, char **argv) {
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    socketInitializeDefault();
    curl_global_init(CURL_GLOBAL_DEFAULT);
    Assets assets = {{regular_ttf, regular_ttf_size},       {semibold_ttf, semibold_ttf_size},
                     {bold_ttf, bold_ttf_size},             {farol_rgba, farol_rgba_size},
                     {llama_rgba, llama_rgba_size},         {nucleo_rgba, nucleo_rgba_size}};
    if (!ui_init(&assets, NULL)) { // no panel: say so on the text console instead of a black screen
        ui_exit();
        consoleInit(NULL);
        printf("Preterna no pudo abrir su pantalla. Pulsa + para salir.\n");
        while (appletMainLoop()) {
            padUpdate(&pad);
            if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
                break;
            consoleUpdate(NULL);
        }
        consoleExit(NULL);
        curl_global_cleanup();
        socketExit();
        return 0;
    }
    panel.log = log_buf;
    panel.progress = -1;
    panel.wait = true;
    self = argc > 0 ? argv[0] : NULL;
    read_mode();
    show();
    work(start);
    PadRepeater repeat;
    padRepeaterInitialize(&repeat, 20, 4);

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 down = padGetButtonsDown(&pad);
        padRepeaterUpdate(&repeat, padGetButtons(&pad) &
                                       (HidNpadButton_AnyUp | HidNpadButton_AnyDown |
                                        HidNpadButton_AnyLeft | HidNpadButton_AnyRight));
        u64 moved = padRepeaterGetButtons(&repeat) | down; // the repeater alone misses the first press
        if (panel.ask_mod || panel.asking || panel.update || panel.ask_overclock)
            down = answer(down, moved);
        if (panel.ask_mod) {
            if (down & HidNpadButton_A) {
                work(install_mod);
            } else if (down & HidNpadButton_B) {
                panel.ask_mod = false;
                write_file(DELUXE_NO, mod_tag, strlen(mod_tag));
                show();
            }
        } else if (panel.asking) {
            if (down & HidNpadButton_A) {
                restart_console();
            } else if (down & HidNpadButton_B) {
                panel.asking = false;
                show();
            }
        } else if (panel.update) {
            if (down & HidNpadButton_A) {
                work(install_update);
                if (reopen)
                    break;
            } else if (down & HidNpadButton_B) {
                panel.update = NULL;
                show();
            }
        } else if (panel.ask_overclock) {
            if (down & HidNpadButton_A) {
                work(switch_overclock);
            } else if (down & HidNpadButton_B) {
                panel.ask_overclock = false; // back to the menu
                show();
            }
        } else if (panel.mod_menu) {
            if ((down & HidNpadButton_A) && panel.mod_row == MOD_INSTALL) {
                work(install_mod);
            } else if ((down & HidNpadButton_A) && panel.mod_row == MOD_REMOVE) {
                work(uninstall_mod);
            } else if ((down & HidNpadButton_A) && panel.overclock) {
                work(switch_overclock);
            } else if (down & HidNpadButton_A) {
                panel.ask_overclock = true;
                show();
            } else if (down & HidNpadButton_B) {
                panel.mod_menu = false;
                show();
            } else {
                move_row(moved, &panel.mod_row, N_MOD_DO, ui_can_mod);
            }
        } else if (panel.picking) {
            if (down & HidNpadButton_A) {
                set_flag();
            } else if (down & HidNpadButton_B) {
                panel.picking = false;
                show();
            } else {
                move_pick(moved);
            }
        } else if ((down & HidNpadButton_Plus) ||
                   ((down & HidNpadButton_A) && panel.row == DO_EXIT)) {
            break;
        } else if (panel.busy) { // the console is restarting
        } else if (!(down & HidNpadButton_A)) {
            move_row(moved, &panel.row, N_DO, ui_can);
        } else if (panel.row == DO_FLAG) {
            panel.picking = true;
            panel.pick = panel.flag;
            show();
        } else if (panel.row == DO_MOD) {
            read_mod();
            panel.mod_menu = true;
            panel.mod_row = MOD_INSTALL;
            show();
        } else {
            work(panel.row == DO_SERVERS ? to_lanterna : to_nintendo);
        }
        draw(); // waits for the screen: 60 times a second
    }
    panel.leaving = true;
    show();
    for (int i = 0; i < 15; i++)
        draw();

    ui_exit();
    curl_global_cleanup();
    socketExit();
    return 0;
}
