#include "ui.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <math.h>
#include <stdio.h>

#include "bandera.h"
#include "preterna.h"

#define W 1280
#define H 720

enum { REGULAR, SEMIBOLD, BOLD };
enum { NORMAL, PRIMARY, OFF }; // action rows
// The design's palette: night, panels, lantern light, text.
enum {
    BG = 0x0E1222, CARD = 0x161B30, ROW = 0x1B2140, ROW_HI = 0x232A4D, LINE = 0x2A3152,
    AMBER = 0xFFB547, INK = 0x1A1206, TEXT = 0xF4F1EA, SOFT = 0xC9D1E6, MUTED = 0xA7B0C8,
    DIM = 0x5F6889, GREEN_BG = 0x1F4D3A, GREEN = 0x9BF0C4, RED_BG = 0x5A2330, RED = 0xFFB3BD,
};

typedef struct {
    const char *glyph, *title, *sub, *hint; // hint: its short name in the footer
    int style;
} Action;

typedef struct {
    const char *text;
    int bg, fg;
} Tag;

static SDL_Window *win;
static SDL_Renderer *R;
static const Assets *A;
static TTF_Font *fonts[3][64];
static SDL_Texture *discs[64], *farol_on, *farol_off, *marca;

static SDL_Color rgb(int c) { return (SDL_Color){(Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, 255}; }

static TTF_Font *font(int face, int size) {
    if (!fonts[face][size]) {
        const Blob *b = face == BOLD ? &A->bold : face == SEMIBOLD ? &A->semibold : &A->regular;
        fonts[face][size] = TTF_OpenFontRW(SDL_RWFromConstMem(b->data, (int)b->size), 1, size);
    }
    return fonts[face][size];
}

static int height(int face, int size) {
    TTF_Font *f = font(face, size);
    return f ? TTF_FontHeight(f) : size;
}

static int width(int face, int size, const char *s) {
    int w = 0;
    TTF_Font *f = font(face, size);
    if (f)
        TTF_SizeUTF8(f, s, &w, NULL);
    return w;
}

// Draws s with its top-left corner at (x, y), breaking lines at wrap pixels when wrap > 0. Text
// taller than max_h keeps only its last whole lines: the end of a long log is what matters.
static SDL_Point text_tail(int face, int size, int color, const char *s, int x, int y, int wrap,
                           int max_h) {
    SDL_Point drawn = {0, 0};
    TTF_Font *f = font(face, size);
    if (!f || !s || !*s)
        return drawn;
    SDL_Surface *su = wrap > 0 ? TTF_RenderUTF8_Blended_Wrapped(f, s, rgb(color), (Uint32)wrap)
                               : TTF_RenderUTF8_Blended(f, s, rgb(color));
    SDL_Texture *t = su ? SDL_CreateTextureFromSurface(R, su) : NULL;
    if (t) {
        int skip = TTF_FontLineSkip(f), top = su->h > max_h ? su->h - max_h : 0;
        top = SDL_min((top + skip - 1) / skip * skip, su->h); // start on a line
        drawn = (SDL_Point){su->w, su->h - top};
        SDL_RenderCopy(R, t, &(SDL_Rect){0, top, su->w, drawn.y},
                       &(SDL_Rect){x, y, su->w, drawn.y});
        SDL_DestroyTexture(t);
    }
    SDL_FreeSurface(su);
    return drawn;
}

static SDL_Point text(int face, int size, int color, const char *s, int x, int y, int wrap) {
    return text_tail(face, size, color, s, x, y, wrap, 1 << 20);
}

// A white disc of radius r with a soft edge, tinted when drawn.
static SDL_Texture *disc(int r) {
    if (r < 1 || r > 63)
        return NULL;
    if (discs[r])
        return discs[r];
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 2 * r, 2 * r, 32, SDL_PIXELFORMAT_RGBA32);
    if (!s)
        return NULL;
    for (int y = 0; y < 2 * r; y++)
        for (int x = 0; x < 2 * r; x++) {
            float dx = x + 0.5f - r, dy = y + 0.5f - r, a = r + 0.5f - sqrtf(dx * dx + dy * dy);
            Uint8 *px = (Uint8 *)s->pixels + y * s->pitch + x * 4;
            px[0] = px[1] = px[2] = 255;
            px[3] = a <= 0 ? 0 : a >= 1 ? 255 : (Uint8)(a * 255);
        }
    discs[r] = SDL_CreateTextureFromSurface(R, s);
    SDL_FreeSurface(s);
    return discs[r];
}

static void fill(int x, int y, int w, int h, int color) {
    SDL_Color c = rgb(color);
    SDL_SetRenderDrawColor(R, c.r, c.g, c.b, 255);
    SDL_RenderFillRect(R, &(SDL_Rect){x, y, w, h});
}

// Rectangle with round corners: three plain rectangles and the four quarters of a disc.
static void round_rect(int x, int y, int w, int h, int r, int color) {
    r = SDL_min(r, SDL_min(w, h) / 2);
    fill(x + r, y, w - 2 * r, h, color);
    fill(x, y + r, r, h - 2 * r, color);
    fill(x + w - r, y + r, r, h - 2 * r, color);
    SDL_Texture *t = disc(r);
    SDL_Color c = rgb(color);
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    for (int i = 0; i < 4; i++) {
        int qx = i & 1, qy = i >> 1;
        SDL_RenderCopy(R, t, &(SDL_Rect){qx * r, qy * r, r, r},
                       &(SDL_Rect){x + qx * (w - r), y + qy * (h - r), r, r});
    }
}

// A controller button: a light disc with its letter.
static void glyph(int x, int y, int d, const char *g, int size, bool off) {
    round_rect(x, y, d, d, d / 2, off ? LINE : TEXT);
    text(BOLD, size, off ? DIM : BG, g, x + (d - width(BOLD, size, g)) / 2,
         y + (d - height(BOLD, size)) / 2, 0);
}

static int pill(int x, int y, Tag t) {
    int h = height(SEMIBOLD, 15) + 10;
    round_rect(x, y, width(SEMIBOLD, 15, t.text) + 28, h, h / 2, t.bg);
    text(SEMIBOLD, 15, t.fg, t.text, x + 14, y + 5, 0);
    return h;
}

// Label at the top right (boot mode, version). Returns its left edge.
static int chip(int right, const char *s, bool dot) {
    int h = height(REGULAR, 16) + 16, pad = dot ? 32 : 16;
    int x = right - (width(REGULAR, 16, s) + pad + 16), y = 52 - h / 2;
    round_rect(x, y, right - x, h, h / 2, ROW);
    if (dot)
        round_rect(x + 16, 48, 8, 8, 4, AMBER);
    text(REGULAR, 16, SOFT, s, x + pad, y + 8, 0);
    return x;
}

static void row(int x, int y, const Action *a) {
    bool off = a->style == OFF;
    if (a->style == PRIMARY) {
        round_rect(x, y, 528, 88, 20, AMBER);
        round_rect(x + 3, y + 3, 522, 82, 17, ROW_HI);
    } else {
        round_rect(x, y, 528, 88, 20, off ? CARD : ROW);
    }
    glyph(x + 22, y + 22, 44, a->glyph, a->glyph[0] == '+' ? 24 : 20, off);
    text(SEMIBOLD, 23, off ? DIM : TEXT, a->title, x + 84, y + 17, 0);
    text(REGULAR, 16, off ? DIM : MUTED, a->sub, x + 84, y + 50, 0);
}

static void button(int x, int y, int w, const char *g, const char *label, bool primary) {
    if (primary) {
        round_rect(x, y, w, 64, 20, AMBER);
        round_rect(x + 3, y + 3, w - 6, 58, 17, ROW_HI);
    } else {
        round_rect(x, y, w, 64, 20, LINE);
    }
    glyph(x + 14, y + 14, 36, g, 17, false);
    text(SEMIBOLD, 21, TEXT, label, x + 62, y + (64 - height(SEMIBOLD, 21)) / 2, 0);
}

// Darkens what is on screen, for a question or a list over it.
static void shade(void) {
    SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(R, 5, 8, 18, 200);
    SDL_RenderFillRect(R, NULL);
    SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_NONE);
}

static void question(const char *title, const char *body, const char *yes, const char *no) {
    shade();
    round_rect(320, 196, 640, 300, 28, ROW);
    int y = 236 + text(BOLD, 32, TEXT, title, 360, 236, 560).y + 10;
    text(REGULAR, 19, SOFT, body, 360, y, 560);
    button(360, 392, 272, "A", yes, true);
    button(648, 392, 272, "B", no, false);
}

static void hint(int *x, int y, const char *g, const char *label) {
    glyph(*x, y, 28, g, 14, false);
    *x += 36 + text(REGULAR, 16, SOFT, label, *x + 36, y + 14 - height(REGULAR, 16) / 2, 0).x + 28;
}

// The flags, PICK_ROWS at a time, around the one chosen. Row -1 is the account's own country.
static void flag_list(const Panel *p) {
    shade();
    round_rect(320, 40, 640, 640, 28, ROW);
    text(BOLD, 32, TEXT, "Elige tu bandera", 360, 64, 0);
    text(REGULAR, 16, MUTED, "La que ven los demás en Mario Kart 8 Deluxe 4.0.1", 360, 108, 0);
    int first = SDL_max(-1, SDL_min(p->pick - PICK_ROWS / 2, N_COUNTRIES - PICK_ROWS));
    for (int i = first, y = 144; i < first + PICK_ROWS; i++, y += 57) {
        if (i == p->pick) {
            round_rect(348, y, 584, 53, 16, AMBER);
            round_rect(351, y + 3, 578, 47, 13, ROW_HI);
        }
        int ty = y + (53 - height(SEMIBOLD, 21)) / 2;
        text(SEMIBOLD, 21, i == p->pick ? TEXT : SOFT, i < 0 ? "La de tu cuenta" : COUNTRIES[i].name,
             372, ty, 0);
        if (i == p->flag)
            text(REGULAR, 16, AMBER, "Actual", 908 - width(REGULAR, 16, "Actual"),
                 y + (53 - height(REGULAR, 16)) / 2, 0);
    }
    int x = 360;
    hint(&x, 628, "A", "Elegir");
    hint(&x, 628, "B", "Cancelar");
    text(REGULAR, 16, MUTED, "Izquierda y derecha: avanzar más", x, 642 - height(REGULAR, 16) / 2, 0);
}

// SSBU Online Deluxe: install or update, its overclock, uninstall.
static void mod_menu(const Panel *p) {
    char state[96];
    bool here = p->mod != MOD_NONE;
    const char *version = p->mod_version ? p->mod_version : "";
    snprintf(state, sizeof state, "%s%s",
             p->mod == MOD_NONE     ? "No está instalado"
             : p->mod == MOD_OLD    ? "Instalado. Hay una versión nueva: "
             : p->mod == MOD_LATEST ? "Instalado y al día: "
                                    : "Instalado",
             p->mod == MOD_OLD || p->mod == MOD_LATEST ? version : "");
    const Action acts[3] = {
        {"A", !here ? "Instalar" : p->mod == MOD_OLD ? "Actualizar" : "Volver a instalar",
         "Se descarga de GitHub, de sus autores", NULL, PRIMARY},
        {"X", p->overclock ? "Overclock: activado" : "Overclock: apagado",
         p->overclock           ? "Púlsalo para apagarlo"
         : p->mod == MOD_LATEST ? "Púlsalo para activarlo. Más calor y más batería"
         : here                 ? "Primero actualiza el mod"
                                : "Primero instala el mod",
         NULL, p->overclock || p->mod == MOD_LATEST ? NORMAL : OFF},
        {"Y", "Desinstalar", "Quita el mod. Tus otros mods se quedan", NULL, here ? NORMAL : OFF},
    };
    shade();
    round_rect(336, 96, 608, 528, 28, CARD);
    text(BOLD, 32, TEXT, "SSBU Online Deluxe", 376, 124, 0);
    text(REGULAR, 17, p->mod == MOD_OLD ? AMBER : MUTED, state, 376, 172, 0);
    for (int i = 0; i < 3; i++)
        row(376, 220 + 102 * i, &acts[i]);
    int x = 376;
    hint(&x, 560, "B", "Cerrar");
}

void ui_show(const Panel *p) {
    // What the status card says.
    Tag tag = {"Modo Nintendo", LINE, SOFT};
    const char *title = "Lanterna está apagado",
               *body = "Pulsa A para conectar esta consola a los servidores de Lanterna.";
    char buf[400];
    const char *log = p->log ? p->log : "";
    while (*log == '\n')
        log++;
    if (p->busy) {
        tag = (Tag){"Trabajando", LINE, SOFT};
        title = p->busy;
        body = log;
    } else if (p->failed) {
        tag = (Tag){"No se completó", RED_BG, RED};
        title = "Algo salió mal";
        body = log;
    } else if (p->note) {
        tag = (Tag){"Listo", GREEN_BG, GREEN};
        title = p->note;
        body = log;
    } else if (p->done) {
        tag = (Tag){"Falta reiniciar", AMBER, INK};
        title = p->done;
        body = "Los cambios se aplican al reiniciar la consola.";
    } else if (p->active) {
        title = "Modo Lanterna activo";
        if (p->check == CHECK_PENDING) {
            tag = (Tag){"Comprobando", LINE, SOFT};
            body = "Comprobando la conexión segura con el servidor de Lanterna…";
        } else if (p->check == CHECK_OK) {
            tag = (Tag){"Listo", GREEN_BG, GREEN};
            body = "Esta consola confía en el servidor de Lanterna. Abre SSBU o MK8D y entra en "
                   "línea.";
        } else if (p->check == CHECK_NO_SERVER) {
            tag = (Tag){"Sin respuesta", AMBER, INK};
            snprintf(buf, sizeof buf,
                     "El servidor no respondió%s%s%s. Revisa el internet de la consola y "
                     "entra en tu cuenta en " PAGE_URL " desde esta misma red.",
                     p->code ? " (" : "", p->code ? p->code : "", p->code ? ")" : "");
            body = buf;
        } else {
            tag = (Tag){"Revisar", RED_BG, RED};
            snprintf(buf, sizeof buf,
                     "Esta consola no acepta el certificado de Lanterna (%s): los juegos no "
                     "podrán conectarse. Reinicia y vuelve a abrir Preterna; si sigue igual, lee "
                     "«Si algo falla» en la guía.",
                     p->code ? p->code : "sin código");
            body = buf;
        }
    }

    bool on = p->active;
    Action acts[5] = {
        on ? (Action){"A", "Actualizar servidores", "Por si ocurren cambios en el servidor",
                      "Actualizar", PRIMARY}
           : (Action){"A", "Cambiar a Lanterna", "Conecta la consola a los servidores de Lanterna",
                      "Cambiar a Lanterna", PRIMARY},
        {"X", "Cambiar bandera", "La que ven los demás en Mario Kart 8", "Bandera", NORMAL},
        {"−", "SSBU Online Deluxe",
         p->mod == MOD_NONE  ? "Menos lag en Smash. No está instalado"
         : p->mod == MOD_OLD ? "Hay una versión nueva del mod"
         : p->overclock      ? "Instalado, con overclock"
                             : "Instalado, sin overclock",
         "Deluxe", NORMAL},
        on ? (Action){"Y", "Volver a Nintendo", "Quita Lanterna y deja todo como estaba",
                      "Volver a Nintendo", NORMAL}
           : (Action){"Y", "Volver a Nintendo", "Ya estás en modo Nintendo", NULL, OFF},
        {"+", "Salir", "Los cambios se aplican al reiniciar", "Salir", NORMAL},
    };
    int n = 5;
    if (!on) { // the flag and the mod are for playing on Lanterna
        acts[1] = acts[3];
        acts[2] = acts[4];
        n = 3;
    }
    for (int i = 0; p->busy && i < n; i++)
        acts[i].style = OFF;

    SDL_Color bg = rgb(BG);
    SDL_SetRenderDrawColor(R, bg.r, bg.g, bg.b, 255);
    SDL_RenderClear(R);

    // Top bar: logo, name, boot mode and version.
    SDL_RenderCopy(R, marca, NULL, &(SDL_Rect){56, 30, 44, 44});
    int name_w = text(BOLD, 30, TEXT, "Preterna", 114, 52 - height(BOLD, 30) / 2, 0).x;
    text(REGULAR, 17, MUTED, "para Lanterna", 128 + name_w, 55 - height(REGULAR, 17) / 2, 0);
    chip(chip(1224, "v" VERSION, false) - 10, p->emummc ? "emuMMC" : "sysMMC", true);

    // Status card.
    round_rect(56, 104, 608, 540, 28, CARD);
    SDL_RenderSetClipRect(R, &(SDL_Rect){56, 104, 608, 516}); // a long log stops inside the card
    int x = 96, y = 140;
    SDL_RenderCopy(R, on ? farol_on : farol_off, NULL, &(SDL_Rect){x, y, 168, 168});
    y += 188;
    y += pill(x, y, tag) + 10;
    y += text(BOLD, 44, TEXT, title, x, y, 528).y + 10;
    y += text_tail(REGULAR, 19, SOFT, body, x, y, 528, 104 + 516 - 12 - y).y + 20;
    if (on && !p->busy && !p->failed && !p->note) {
        const char *const info[4][2] = {{"Servidor", SERVER_IP},
                                        {"Respaldo", "switch/preterna/respaldo"},
                                        {"Bandera", p->flag < 0 ? "la de tu cuenta"
                                                               : COUNTRIES[p->flag].name},
                                        {"Deluxe", p->deluxe}};
        for (int i = 0; i < (p->deluxe ? 4 : 3); i++, y += height(REGULAR, 16) + 8) {
            text(REGULAR, 16, MUTED, info[i][0], x, y, 0);
            text(REGULAR, 16, TEXT, info[i][1], x + 108, y, 0);
        }
    }
    SDL_RenderSetClipRect(R, NULL);

    // What to do.
    x = 696;
    y = 104 + text(SEMIBOLD, 15, MUTED, "QUÉ QUIERES HACER", x, 104, 0).y + 14;
    for (int i = 0; i < n; i++, y += 102)
        row(x, y, &acts[i]);
    if (!on && !p->busy) {
        int w = text(REGULAR, 16, MUTED, "¿Primera vez? Crea tu cuenta en ", x, y + 6, 0).x;
        text(REGULAR, 16, AMBER, SERVER_IP, x + w, y + 6, 0);
        text(REGULAR, 16, MUTED, "desde esta misma red antes de activar.", x, y + 30, 0);
    }

    // Footer: game versions, and the buttons that do something right now.
    fill(56, 644, 1168, 1, LINE);
    int fy = 682 - height(REGULAR, 16) / 2;
    text(REGULAR, 16, MUTED, "SSBU 13.0.5 · MK8D 4.0.1", 56, fy, 0);
    for (int i = n - 1, hx = 1224; i >= 0; i--) {
        if (acts[i].style == OFF)
            continue;
        hx -= width(REGULAR, 16, acts[i].hint);
        text(REGULAR, 16, SOFT, acts[i].hint, hx, fy, 0);
        hx -= 36;
        glyph(hx, 668, 28, acts[i].glyph, acts[i].glyph[0] == '+' ? 16 : 14, false);
        hx -= 28;
    }
    if (p->picking) {
        flag_list(p);
    } else if (p->ask_mod && p->mod == MOD_NONE) {
        question("¿Instalar Online Deluxe?",
                 "Es un mod que baja el lag de Smash en línea. Queda listo para Quickplay y arenas de "
                 "Lanterna. También puedes hacerlo después, con el botón −.",
                 "Instalar", "Más tarde");
    } else if (p->ask_mod) {
        snprintf(buf, sizeof buf,
                 "Ya salió la %s del mod de Smash. Para jugar con sus opciones, tus amigos también "
                 "tienen que actualizarlo. Puedes hacerlo después, con el botón −.",
                 p->mod_version);
        question("¿Actualizar Online Deluxe?", buf, "Actualizar", "Más tarde");
    } else if (p->asking && p->done) {
        snprintf(buf, sizeof buf, "%s. Los cambios se aplican al reiniciar.", p->done);
        question("¿Reiniciar la consola ahora?", buf, "Reiniciar ahora", "Más tarde");
    } else if (p->update) {
        snprintf(buf, sizeof buf, "Ya salió Preterna %s y tienes la " VERSION
                 ". Se descarga de GitHub y la app se vuelve a abrir.", p->update);
        question("¿Actualizar Preterna?", buf, "Actualizar", "Más tarde");
    } else if (p->ask_overclock) {
        question("¿Activar el overclock?",
                 "En las partidas sube el procesador y la gráfica; la RAM no pasa de su velocidad "
                 "oficial. Va más fluido, pero calienta más y gasta más batería. Es experimental.",
                 "Activar", "Cancelar");
    } else if (p->mod_menu) {
        mod_menu(p);
    }
    SDL_RenderPresent(R);
}

static SDL_Texture *picture(const Blob *b, int side) {
    if (b->size != (size_t)side * side * 4)
        return NULL;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom((void *)b->data, side, side, 32, side * 4,
                                                        SDL_PIXELFORMAT_RGBA32);
    SDL_Texture *t = s ? SDL_CreateTextureFromSurface(R, s) : NULL;
    SDL_FreeSurface(s);
    return t;
}

bool ui_init(const Assets *a, void *target) {
    A = a;
    if (target) {
        R = SDL_CreateSoftwareRenderer(target);
    } else if (SDL_Init(SDL_INIT_VIDEO) == 0 &&
               (win = SDL_CreateWindow("Preterna", 0, 0, W, H, 0))) {
        R = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (R)
            SDL_RenderSetLogicalSize(R, W, H);
    }
    if (!R || TTF_Init() != 0)
        return false;
    farol_on = picture(&a->farol_on, 168);
    farol_off = picture(&a->farol_off, 168);
    marca = picture(&a->marca, 44);
    return farol_on && farol_off && marca && font(REGULAR, 16) && font(SEMIBOLD, 15) &&
           font(BOLD, 30);
}

void ui_exit(void) {
    for (int f = 0; f < 3; f++)
        for (int s = 0; s < 64; s++)
            if (fonts[f][s])
                TTF_CloseFont(fonts[f][s]);
    TTF_Quit();
    if (R)
        SDL_DestroyRenderer(R); // and every texture made with it
    if (win)
        SDL_DestroyWindow(win);
    SDL_Quit();
}
