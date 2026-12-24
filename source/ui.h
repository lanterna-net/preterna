// The panel (the "Panel de estado" design). SDL2 only, no libnx, so this file also builds on a PC
// to look at every screen. main.c says what is happening; ui.c decides what it looks like.
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef enum { CHECK_PENDING, CHECK_OK, CHECK_NO_SERVER, CHECK_UNTRUSTED } Check;

// The rows of the main screen and of the mod's menu, from top to bottom.
enum { DO_SERVERS, DO_FLAG, DO_MOD, DO_NINTENDO, DO_EXIT, N_DO };
enum { MOD_INSTALL, MOD_OVERCLOCK, MOD_REMOVE, N_MOD_DO };

typedef enum { MOD_NONE, MOD_HERE, MOD_OLD, MOD_LATEST } Mod; // MOD_HERE: could not ask GitHub

typedef struct {
    bool active;      // Lanterna mode, according to the state file
    bool emummc;      // this boot is emuMMC
    bool failed;      // the last action did not finish: log says why
    int row;          // the row chosen on the main screen (DO_...)
    int mod_row;      // and in the mod's menu (MOD_...)
    bool no;          // in a question, the button chosen is the second one
    bool asking;      // the "restart now?" question is on screen
    const char *busy; // title while something runs, or NULL
    float progress;   // how far it is, 0 to 1, or less than 0: unknown
    bool wait;        // the app is starting: nothing can be chosen yet
    bool leaving;     // the app is closing
    const char *done; // what the last action did, until the restart
    const char *deluxe; // how the Online Deluxe plugin is, or NULL: not installed
    Mod mod;            // SSBU Online Deluxe on this SD
    const char *mod_version; // the latest one on GitHub, or empty
    bool overclock;     // the mod's overclock is on
    bool mod_menu;      // its menu is on screen
    bool ask_mod;       // the "install / update the mod?" question is on screen
    bool ask_overclock; // the "turn on the overclock?" question is on screen
    const char *note; // title of a finished action that needs no restart: log has the details
    const char *update; // newer version on GitHub: the "update now?" question is on screen
    int flag;         // MK8D flag set on the SD, index in COUNTRIES (bandera.h), or -1
    bool picking;     // the list of flags is on screen
    int pick;         // the row it is on: index in COUNTRIES, or -1 for the account's own
    const char *log;  // what the last action said
    Check check;      // does this console's ssl module accept the server? (Lanterna mode)
    const char *code; // error code of the check, or NULL
} Panel;

#define PICK_ROWS 7 // flags on screen at once
#define DELUXE_READY "listo para Quickplay"

typedef struct {
    const void *data;
    size_t size;
} Blob;
typedef struct {
    Blob regular, semibold, bold, farol, llama, nucleo;
} Assets;

// target NULL: the Switch screen. Otherwise a 1280x720 RGBA32 SDL_Surface to draw into (PC check).
bool ui_init(const Assets *a, void *target);
void ui_show(const Panel *p, float seconds); // draws a frame, `seconds` after the last one
bool ui_can(const Panel *p, int row);     // can this DO_... row be chosen now?
bool ui_can_mod(const Panel *p, int row); // and this MOD_... one?
void ui_exit(void);
