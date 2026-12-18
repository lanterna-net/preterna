// The panel (the "Panel de estado" design). SDL2 only, no libnx, so this file also builds on a PC
// to look at every screen. main.c says what is happening; ui.c decides what it looks like.
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef enum { CHECK_PENDING, CHECK_OK, CHECK_NO_SERVER, CHECK_UNTRUSTED } Check;

typedef struct {
    bool active;      // Lanterna mode, according to the state file
    bool emummc;      // this boot is emuMMC
    bool failed;      // the last action did not finish: log says why
    bool asking;      // the "restart now?" question is on screen
    const char *busy; // title while something runs, or NULL
    const char *done; // what the last action did, until the restart
    const char *log;  // what the last action said
    Check check;      // does this console's ssl module accept the server? (Lanterna mode)
    const char *code; // error code of the check, or NULL
} Panel;

typedef struct {
    const void *data;
    size_t size;
} Blob;
typedef struct {
    Blob regular, semibold, bold, farol_on, farol_off, marca;
} Assets;

// target NULL: the Switch screen. Otherwise a 1280x720 RGBA32 SDL_Surface to draw into (PC check).
bool ui_init(const Assets *a, void *target);
void ui_show(const Panel *p);
void ui_exit(void);
