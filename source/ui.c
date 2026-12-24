#include "ui.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bandera.h"
#include "preterna.h"

#define W 1280
#define H 720
#define LEFT 340    // the middle of the lantern's side
#define LEFT_W 480  // how wide its text is
#define RIGHT 700   // the menus' side
#define RIGHT_W 500
#define ROW_H 84
#define FLAG_H 52
#define FLAG_Y 236

enum { REGULAR, SEMIBOLD, BOLD };
enum { MENU, MOD, FLAGS, N_PAGES };
// The design's palette: night, lantern light, text.
enum {
    BG = 0x0E1222, CARD = 0x1B2140, PLATE = 0x252D52, LINE = 0x2A3152, AMBER = 0xFFB547,
    CORE = 0xFFE7B0, INK = 0x1A1206, TEXT = 0xF4F1EA, SOFT = 0xA7B0C8, DIM = 0x5F6889,
    GREEN_BG = 0x1F4D3A, GREEN = 0x9BF0C4, RED_BG = 0x5A2330, RED = 0xFFB3BD,
};

typedef struct {
    const char *title, *sub;
} Action;

typedef struct {
    const char *text;
    int bg, fg;
} Tag;

typedef struct {
    Uint64 key;
    Uint32 used; // the last frame it was drawn in
    SDL_Texture *t;
    int w, h;
} Cached;

static SDL_Window *win;
static SDL_Renderer *R;
static const Assets *A;
static TTF_Font *fonts[3][64];
static SDL_Texture *discs[64], *farol, *llama, *nucleo, *glow;
static Cached cache[192];
static Uint32 frame;
static float alpha = 1; // of everything drawn from now on
static float dt;        // seconds since the last frame

// Where every animation is. Each value walks to its target a bit per frame, so a new target halfway
// just changes its course.
static struct {
    bool ready;
    float time, lit, small, wait, page[N_PAGES], row_in[N_DO], row_y[N_DO], sel[N_DO], plate;
    float mod_sel[N_MOD_DO], mod_plate, scroll, pick, ask, no, burst, words, bar, leaving;
    Uint64 title;
    const char *done;
    char q_title[80], q_body[320], q_yes[32], q_no[32];
} S;

static float walk(float *v, float to, float speed) {
    *v += (to - *v) * (1 - expf(-speed * dt));
    if (fabsf(to - *v) < 0.002f)
        *v = to;
    return *v;
}

static float out(float t) { // fast first, slow at the end
    t = 1 - SDL_clamp(t, 0.0f, 1.0f);
    return 1 - t * t * t;
}

static int mix(int a, int b, float t) {
    int c = 0;
    for (int s = 0; s < 24; s += 8)
        c |= (int)((a >> s & 255) + ((b >> s & 255) - (a >> s & 255)) * t) << s;
    return c;
}

static Uint8 opaque(float a) { return (Uint8)(SDL_clamp(a * alpha, 0.0f, 1.0f) * 255 + 0.5f); }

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

static Uint64 hash(Uint64 h, const char *s) {
    while (*s)
        h = (h ^ (Uint8)*s++) * 1099511628211u;
    return h;
}

// One line, drawn once in white and kept: colour and transparency are free afterwards.
static const Cached *line(int face, int size, const char *s) {
    Uint64 key = hash(14695981039346656037u ^ (Uint64)(face * 64 + size), s);
    Cached *c = cache;
    for (size_t i = 0; i < SDL_arraysize(cache); i++) {
        if (cache[i].t && cache[i].key == key) {
            cache[i].used = frame;
            return &cache[i];
        }
        if (!cache[i].t || (c->t && cache[i].used < c->used))
            c = &cache[i];
    }
    TTF_Font *f = font(face, size);
    SDL_Surface *su = f ? TTF_RenderUTF8_Blended(f, s, (SDL_Color){255, 255, 255, 255}) : NULL;
    if (!su)
        return NULL;
    if (c->t)
        SDL_DestroyTexture(c->t);
    *c = (Cached){key, frame, SDL_CreateTextureFromSurface(R, su), su->w, su->h};
    SDL_FreeSurface(su);
    return c->t ? c : NULL;
}

static void tinted(SDL_Texture *t, int color, float a, SDL_FRect to) {
    SDL_SetTextureColorMod(t, (Uint8)(color >> 16), (Uint8)(color >> 8), (Uint8)color);
    SDL_SetTextureAlphaMod(t, opaque(a));
    SDL_RenderCopyF(R, t, NULL, &to);
}

// Returns how wide it is.
static int text(int face, int size, int color, const char *s, float x, float y) {
    const Cached *c = *s ? line(face, size, s) : NULL;
    if (!c)
        return 0;
    tinted(c->t, color, 1, (SDL_FRect){x, y, c->w, c->h});
    return c->w;
}

// Breaks s in lines of up to `wide` pixels, and draws the last `most` of them, centered on x or, if
// `left`, from x: the end of a long log is what matters. Returns how tall it is.
static int paragraph(int face, int size, int color, const char *s, float x, float y, int wide,
                     int most, bool left, bool draw) {
    static char lines[64][256];
    int n = 0, step = height(face, size) + size / 5;
    lines[0][0] = 0;
    while (*s && n < 64) {
        size_t word = strcspn(s, " \n");
        char longer[256];
        snprintf(longer, sizeof longer, "%s%s%.*s", lines[n], lines[n][0] ? " " : "", (int)word, s);
        if (lines[n][0] && width(face, size, longer) > wide) {
            if (++n < 64)
                snprintf(lines[n], sizeof lines[n], "%.*s", (int)word, s);
        } else {
            strcpy(lines[n], longer);
        }
        s += word;
        if (*s == '\n' && s[1] && ++n < 64)
            lines[n][0] = 0;
        s += *s != 0;
    }
    n = SDL_min(n + 1, 64);
    int first = SDL_max(0, n - most);
    for (int i = first; draw && i < n; i++)
        text(face, size, color, lines[i], left ? x : x - width(face, size, lines[i]) / 2,
             y + (i - first) * step);
    return (n - first) * step;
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

// Light that fades away from the middle. A bit of noise hides the steps between its shades.
static SDL_Texture *make_glow(void) {
    enum { SIDE = 384 };
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, SIDE, SIDE, 32, SDL_PIXELFORMAT_RGBA32);
    if (!s)
        return NULL;
    Uint32 seed = 1;
    for (int y = 0; y < SIDE; y++)
        for (int x = 0; x < SIDE; x++) {
            float dx = (x + 0.5f) / (SIDE / 2) - 1, dy = (y + 0.5f) / (SIDE / 2) - 1;
            float a = SDL_max(0.0f, 1 - sqrtf(dx * dx + dy * dy));
            seed = seed * 1664525 + 1013904223;
            Uint8 *px = (Uint8 *)s->pixels + y * s->pitch + x * 4;
            px[0] = px[1] = px[2] = 255;
            px[3] = a > 0 ? (Uint8)SDL_min(255.0f, a * a * 250 + (seed >> 24) / 128.0f) : 0;
        }
    SDL_Texture *t = SDL_CreateTextureFromSurface(R, s);
    SDL_FreeSurface(s);
    if (t)
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_ADD);
    return t;
}

static void fill(int x, int y, int w, int h, int color) {
    SDL_SetRenderDrawColor(R, (Uint8)(color >> 16), (Uint8)(color >> 8), (Uint8)color, opaque(1));
    SDL_RenderFillRect(R, &(SDL_Rect){x, y, w, h});
}

// Rectangle with round corners: three plain rectangles and the four quarters of a disc.
static void round_rect(int x, int y, int w, int h, int r, int color) {
    r = SDL_min(r, SDL_min(w, h) / 2);
    fill(x + r, y, w - 2 * r, h, color);
    fill(x, y + r, r, h - 2 * r, color);
    fill(x + w - r, y + r, r, h - 2 * r, color);
    SDL_Texture *t = disc(r);
    SDL_SetTextureColorMod(t, (Uint8)(color >> 16), (Uint8)(color >> 8), (Uint8)color);
    SDL_SetTextureAlphaMod(t, opaque(1));
    for (int i = 0; i < 4; i++) {
        int qx = i & 1, qy = i >> 1;
        SDL_RenderCopy(R, t, &(SDL_Rect){qx * r, qy * r, r, r},
                       &(SDL_Rect){x + qx * (w - r), y + qy * (h - r), r, r});
    }
}

// A controller button: a disc with its letter.
static void glyph(int x, int y, int d, const char *g, int size, int bg, int fg) {
    round_rect(x, y, d, d, d / 2, bg);
    text(BOLD, size, fg, g, x + (d - width(BOLD, size, g)) / 2, y + (d - height(BOLD, size)) / 2);
}

// The buttons that do something now, at the bottom right.
static void hints(const char *const (*h)[2], int n) {
    int x = RIGHT + RIGHT_W;
    while (n--) {
        x -= width(REGULAR, 17, h[n][1]);
        text(REGULAR, 17, SOFT, h[n][1], x, 656 - height(REGULAR, 17) / 2);
        x -= 38;
        glyph(x, 642, 28, h[n][0], 14, LINE, TEXT);
        x -= 28;
    }
}

bool ui_can(const Panel *p, int row) { // the flag and the mod are for playing on Lanterna
    return !p->busy && !p->wait && (p->active || row == DO_SERVERS || row == DO_EXIT);
}

bool ui_can_mod(const Panel *p, int row) {
    return row == MOD_INSTALL ||
           (row == MOD_OVERCLOCK ? p->overclock || p->mod == MOD_LATEST : p->mod != MOD_NONE);
}

// The lantern: its flame never stands still, and lights up when Lanterna is on.
static void lantern(const Panel *p) {
    float t = S.time * (p->busy || p->wait ? 1.9f : 1), side = 300 * (1 - 0.42f * S.small);
    float cx = LEFT, top = 76 + 6 * sinf(S.time * 0.9f) * (1 - S.small), k = side / 64;
    float flick = 0.5f * sinf(t * 7.3f) + 0.3f * sinf(t * 11.9f + 1) + 0.2f * sinf(t * 19.7f + 2);
    float burst = S.burst > 0 ? S.burst * S.burst : 0;
    float light = S.lit * (0.34f + 0.025f * flick) + burst * 0.4f;
    float r = side * (1.25f + 0.02f * flick + 0.5f * burst), fy = top + 38 * k;
    tinted(glow, AMBER, light, (SDL_FRect){cx - r, fy - r, 2 * r, 2 * r});
    tinted(glow, AMBER, light * 0.9f, (SDL_FRect){cx - r / 2.4f, fy - r / 2.4f, r / 1.2f, r / 1.2f});

    // Sparks that rise from it and go out.
    for (int i = 0; i < 16; i++) {
        float life = fmodf(S.time * (0.055f + 0.011f * (i % 5)) + i * 0.618f, 1);
        float x = cx + sinf(i * 2.4f) * (60 + 190 * life) + 14 * sinf(S.time * 0.8f + i);
        float y = fy + 90 - life * (330 + 20 * (i % 4)), d = 7 + 5 * (i % 3);
        float a = S.lit * sinf(life * 3.1416f) * (0.45f + 0.25f * sinf(S.time * 2.1f + i * 1.7f));
        tinted(glow, CORE, a * (1 - S.small), (SDL_FRect){x - d / 2, y - d / 2, d, d});
    }

    SDL_FRect box = {cx - side / 2, top, side, side};
    tinted(farol, mix(DIM, AMBER, S.lit), 1, box);
    // The flame grows from its base, at (32, 46) of the 64x64 picture, and leans a little.
    float grow = 0.72f + 0.28f * S.lit, sy = grow * (1 + 0.055f * flick * S.lit);
    float sx = grow * (1 - 0.035f * flick * S.lit), lean = 0.35f * k * sinf(t * 3.1f) * S.lit;
    SDL_FRect fire = {cx - 32 * k * sx + lean, top + 46 * k * (1 - sy), side * sx, side * sy};
    tinted(llama, mix(LINE, AMBER, S.lit), 1, fire);
    float cy = 1 + 0.09f * sinf(t * 8.7f + 1) * S.lit;
    fire.y = top + 46 * k * (1 - sy * cy);
    fire.h = side * sy * cy;
    tinted(nucleo, mix(DIM, CORE, S.lit), 1, fire);
}

// Under the lantern: a word, what is happening, and what to do about it.
static void status(const Panel *p) {
    Tag tag = {"Modo Nintendo", LINE, SOFT};
    const char *title = "Lanterna está apagado",
               *body = "¿Primera vez? Crea antes tu cuenta en " SERVER_IP ", desde el teléfono o la PC.";
    char buf[400];
    const char *log = p->log ? p->log : "";
    log += strspn(log, "\n");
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
    } else if (p->active && p->check == CHECK_PENDING) {
        tag = (Tag){"Comprobando", LINE, SOFT};
        title = "Modo Lanterna activo";
        body = "Probando la conexión con el servidor…";
    } else if (p->active && p->check == CHECK_OK) {
        tag = (Tag){"Listo", GREEN_BG, GREEN};
        title = "Modo Lanterna activo";
        body = "Abre Smash o Mario Kart 8 y entra en línea.";
    } else if (p->active && p->check == CHECK_NO_SERVER) {
        tag = (Tag){"Sin respuesta", AMBER, INK};
        title = "El servidor no contesta";
        snprintf(buf, sizeof buf,
                 "Revisa el internet de la consola. Mira si el servidor está encendido en " PAGE_URL
                 "estado%s%s%s",
                 p->code ? " (" : "", p->code ? p->code : "", p->code ? ")" : "");
        body = buf;
    } else if (p->active) {
        tag = (Tag){"Revisar", RED_BG, RED};
        title = "Falta un paso";
        snprintf(buf, sizeof buf,
                 "Esta consola no acepta el certificado de Lanterna (%s). Reinicia y vuelve a abrir "
                 "Preterna; si sigue igual, lee «Si algo falla» en la guía.",
                 p->code ? p->code : "sin código");
        body = buf;
    }

    Uint64 key = hash(hash(1, title), tag.text);
    if (key != S.title) { // new words come up from below
        S.title = key;
        S.words = 0;
    }
    S.words = SDL_min(1.0f, S.words + dt / 0.32f);
    float old = alpha, y = 416 - 150 * S.small + 14 * (1 - out(S.words));
    alpha *= out(S.words);
    int h = height(SEMIBOLD, 15) + 10, w = width(SEMIBOLD, 15, tag.text) + 28;
    round_rect(LEFT - w / 2, (int)y, w, h, h / 2, tag.bg);
    text(SEMIBOLD, 15, tag.fg, tag.text, LEFT - w / 2 + 14, (int)y + 5);
    y += h + 12;
    y += paragraph(BOLD, 36, TEXT, title, LEFT, y, LEFT_W + 40, 2, false, true) + 6;
    y += paragraph(REGULAR, 19, SOFT, body, LEFT, y, LEFT_W, p->failed ? 9 : 4, false, true) + 14;
    if (p->busy) { // how far it is or, if nobody knows, that it goes on
        round_rect(LEFT - 160, (int)y, 320, 6, 3, LINE);
        walk(&S.bar, SDL_max(p->progress, 0.0f), 10);
        float from = 0, to = S.bar;
        if (p->progress < 0) {
            float m = fmodf(S.time * 0.8f, 1.4f) - 0.4f;
            from = SDL_max(m, 0.0f);
            to = SDL_min(m + 0.4f, 1.0f);
        }
        if ((to - from) * 320 >= 6)
            round_rect(LEFT - 160 + (int)(from * 320), (int)y, (int)((to - from) * 320), 6, 3, AMBER);
    } else {
        S.bar = 0;
    }
    alpha = old;
}

// s: from 0, any row, to 1, the chosen one. Only that one shows its second line.
static void row(float x, float y, const Action *a, float s, bool off, bool news) {
    float old = alpha, ty = y + (ROW_H - height(SEMIBOLD, 25)) / 2 - 14 * s;
    int w = text(SEMIBOLD, 25, off ? DIM : mix(SOFT, TEXT, s), a->title, x + 30, ty);
    if (news)
        round_rect((int)x + 30 + w + 14, (int)ty + height(SEMIBOLD, 25) / 2 - 4, 8, 8, 4, AMBER);
    alpha *= s;
    text(REGULAR, 17, SOFT, a->sub, x + 30, y + 46 + 6 * (1 - s));
    alpha = old;
}

static void plate(float x, float y, int h) {
    round_rect((int)x, (int)(y + 0.5f), RIGHT_W, h, 22, PLATE);
    glyph((int)x + RIGHT_W - 62, (int)(y + 0.5f) + h / 2 - 18, 36, "A", 17, AMBER, INK);
}

static void menu(const Panel *p, float x) {
    const Action acts[N_DO] = {
        p->active ? (Action){"Actualizar servidores", "Por si algo cambió en el servidor"}
                  : (Action){"Cambiar a Lanterna", "Conecta esta consola a Lanterna"},
        {"Bandera", p->flag < 0 ? "La de tu cuenta, en Mario Kart 8" : COUNTRIES[p->flag].name},
        {"SSBU Online Deluxe", p->mod == MOD_NONE  ? "Menos lag en Smash. No está instalado"
                               : p->mod == MOD_OLD ? "Hay una versión nueva"
                               : p->deluxe && strcmp(p->deluxe, DELUXE_READY) != 0 ? p->deluxe
                               : p->overclock ? "Listo para jugar, con overclock"
                                              : "Listo para jugar"},
        {"Volver a Nintendo", "Quita Lanterna y deja todo como estaba"},
        {"Salir", "Vuelve al menú de homebrew"},
    };
    int n = 0, at = 0;
    for (int i = 0; i < N_DO; i++)
        n += p->active || i == DO_SERVERS || i == DO_EXIT;
    float old = alpha;
    for (int i = 0; i < N_DO; i++) {
        bool here = p->active || i == DO_SERVERS || i == DO_EXIT;
        float y = 354 - n * ROW_H / 2 + at * ROW_H;
        at += here;
        if (!S.ready || S.row_in[i] == 0)
            S.row_y[i] = y;
        walk(&S.row_y[i], y, 12);
        if (S.time > 0.25f + 0.06f * i) // one after the other when the app opens
            walk(&S.row_in[i], here, 9);
        walk(&S.sel[i], i == p->row && S.wait < 0.5f, 16);
    }
    if (!S.ready)
        S.plate = S.row_y[p->row];
    walk(&S.plate, S.row_y[p->row], 18);
    alpha = old * (1 - S.wait) * S.row_in[p->row];
    plate(x, S.plate, ROW_H);
    for (int i = 0; i < N_DO; i++) {
        alpha = old * S.row_in[i] * (1 - 0.65f * S.wait);
        if (alpha > 0)
            row(x + 24 * (1 - S.row_in[i]), S.row_y[i], &acts[i], S.sel[i], false,
                i == DO_MOD && p->mod == MOD_OLD);
    }
    alpha = old * (1 - S.wait);
    hints((const char *const[][2]){{"A", "Elegir"}, {"+", "Salir"}}, 2);
    alpha = old;
}

static void heading(float x, const char *title, const char *sub, int color) {
    text(BOLD, 34, TEXT, title, x + 30, 138);
    text(REGULAR, 18, color, sub, x + 30, 184);
    hints((const char *const[][2]){{"A", "Elegir"}, {"B", "Volver"}}, 2);
}

// SSBU Online Deluxe: install or update, its overclock, uninstall.
static void mod_menu(const Panel *p, float x) {
    char state[96];
    bool here = p->mod != MOD_NONE;
    snprintf(state, sizeof state, "%s%s",
             p->mod == MOD_NONE     ? "No está instalado"
             : p->mod == MOD_OLD    ? "Hay una versión nueva: "
             : p->mod == MOD_LATEST ? "Instalado y al día: "
                                    : "Instalado",
             (p->mod == MOD_OLD || p->mod == MOD_LATEST) && p->mod_version ? p->mod_version : "");
    const Action acts[N_MOD_DO] = {
        {!here ? "Instalar" : p->mod == MOD_OLD ? "Actualizar" : "Volver a instalar",
         "Se descarga de GitHub, de sus autores"},
        {p->overclock ? "Overclock: activado" : "Overclock: apagado",
         p->overclock ? "Elígelo para apagarlo" : "Más fluido, pero más calor y más batería"},
        {"Desinstalar", "Tus otros mods se quedan"},
    };
    heading(x, "SSBU Online Deluxe", state, p->mod == MOD_OLD ? AMBER : SOFT);
    walk(&S.mod_plate, FLAG_Y + 12 + ROW_H * p->mod_row, S.page[MOD] < 0.1f ? 1000 : 18);
    plate(x, S.mod_plate, ROW_H);
    for (int i = 0; i < N_MOD_DO; i++)
        row(x, FLAG_Y + 12 + ROW_H * i, &acts[i], walk(&S.mod_sel[i], i == p->mod_row, 16),
            !ui_can_mod(p, i), false);
}

// The flags. Row -1 is the account's own country.
static void flag_list(const Panel *p, float x) {
    float old = alpha, fast = S.page[FLAGS] < 0.1f ? 1000 : 16;
    heading(x, "Tu bandera", "La ven los demás en Mario Kart 8 Deluxe 4.0.1", SOFT);
    int first = SDL_max(-1, SDL_min(p->pick - PICK_ROWS / 2, N_COUNTRIES - PICK_ROWS));
    walk(&S.scroll, first, fast);
    walk(&S.pick, p->pick, fast);
    SDL_RenderSetClipRect(R, &(SDL_Rect){RIGHT - 60, FLAG_Y, RIGHT_W + 120, FLAG_H * PICK_ROWS});
    plate(x, FLAG_Y + (S.pick - S.scroll) * FLAG_H, FLAG_H);
    for (int i = SDL_max(-1, (int)floorf(S.scroll)); i <= S.scroll + PICK_ROWS && i < N_COUNTRIES;
         i++) {
        float y = FLAG_Y + (i - S.scroll) * FLAG_H, near = 1 - SDL_min(1.0f, fabsf(i - S.pick));
        int w = text(SEMIBOLD, 22, mix(SOFT, TEXT, near), i < 0 ? "La de tu cuenta" : COUNTRIES[i].name,
                     x + 30, y + (FLAG_H - height(SEMIBOLD, 22)) / 2);
        if (i == p->flag)
            text(REGULAR, 16, AMBER, "Actual", x + 30 + w + 16,
                 y + (FLAG_H - height(REGULAR, 16)) / 2 + 2);
    }
    SDL_RenderSetClipRect(R, NULL);
    alpha = old;
}

static bool ask(const Panel *p, char title[80], char body[320], const char **yes, const char **no) {
    *no = "Más tarde";
    if (p->busy || p->wait) {
        return false;
    } else if (p->ask_mod && p->mod == MOD_NONE) {
        strcpy(title, "¿Instalar Online Deluxe?");
        strcpy(body, "Es un mod que baja el lag de Smash en línea. Queda listo para Quickplay y "
                     "arenas de Lanterna.");
        *yes = "Instalar";
    } else if (p->ask_mod) {
        strcpy(title, "¿Actualizar Online Deluxe?");
        snprintf(body, 320, "Ya salió la %s del mod de Smash. Para usar sus opciones, tus amigos "
                            "también tienen que actualizarlo.", p->mod_version);
        *yes = "Actualizar";
    } else if (p->asking && p->done) {
        strcpy(title, "¿Reiniciar la consola?");
        snprintf(body, 320, "%s. Los cambios se aplican al reiniciar.", p->done);
        *yes = "Reiniciar";
    } else if (p->update) {
        strcpy(title, "¿Actualizar Preterna?");
        snprintf(body, 320, "Ya salió la versión %s y tienes la " VERSION ". La app se vuelve a abrir "
                            "sola.", p->update);
        *yes = "Actualizar";
    } else if (p->ask_overclock) {
        strcpy(title, "¿Activar el overclock?");
        strcpy(body, "En las partidas sube el procesador y la gráfica; la RAM no pasa de su velocidad "
                     "oficial. Calienta más y gasta más batería. Es experimental.");
        *yes = "Activar";
        *no = "Cancelar";
    } else {
        return false;
    }
    return true;
}

static void question(const Panel *p) {
    char title[80], body[320];
    const char *yes = "", *no;
    bool open = ask(p, title, body, &yes, &no);
    if (open && (strcmp(title, S.q_title) != 0 || strcmp(body, S.q_body) != 0)) {
        strcpy(S.q_title, title);
        strcpy(S.q_body, body);
        snprintf(S.q_yes, sizeof S.q_yes, "%s", yes);
        snprintf(S.q_no, sizeof S.q_no, "%s", no);
        S.ask = 0; // another question: it comes in again
    }
    if (walk(&S.ask, open, open ? 13 : 20) == 0) // the words stay while it goes away
        return;
    walk(&S.no, open && p->no, 20);
    float old = alpha;
    alpha = old * S.ask * 0.72f;
    fill(0, 0, W, H, 0x05080F);
    alpha = old * S.ask;
    int tall = paragraph(REGULAR, 20, SOFT, S.q_body, 0, 0, 520, 9, true, false);
    int h = 40 + 44 + 12 + tall + 28 + 64 + 40, x = 340, y = (H - h) / 2 + (int)(28 * (1 - S.ask));
    round_rect(x, y, 600, h, 32, CARD);
    text(BOLD, 32, TEXT, S.q_title, x + 40, y + 38);
    paragraph(REGULAR, 20, SOFT, S.q_body, x + 40, y + 40 + 44 + 12, 520, 9, true, true);
    y += h - 40 - 64;
    round_rect(x + 40, y, 252, 64, 22, LINE);
    round_rect(x + 308, y, 252, 64, 22, LINE);
    round_rect(x + 40 + (int)(268 * S.no + 0.5f), y, 252, 64, 22, AMBER);
    const char *const words[2][2] = {{"A", S.q_yes}, {"B", S.q_no}};
    for (int i = 0; i < 2; i++) {
        float on = i ? S.no : 1 - S.no;
        int bx = x + 40 + 268 * i, w = 28 + 12 + width(SEMIBOLD, 21, words[i][1]);
        glyph(bx + (252 - w) / 2, y + 18, 28, words[i][0], 14, mix(BG, INK, on), mix(SOFT, AMBER, on));
        text(SEMIBOLD, 21, mix(SOFT, INK, on), words[i][1], bx + (252 - w) / 2 + 40,
             y + (64 - height(SEMIBOLD, 21)) / 2);
    }
    alpha = old;
}

void ui_show(const Panel *p, float seconds) {
    dt = seconds;
    frame++;
    S.time += dt;
    walk(&S.leaving, p->leaving, 14);
    alpha = 1;
    SDL_SetRenderDrawColor(R, BG >> 16, BG >> 8 & 255, BG & 255, 255);
    SDL_RenderClear(R);
    alpha = out(S.time / 0.5f) * (1 - S.leaving);

    if (S.time > 0.35f) // it is lit in front of you
        walk(&S.lit, p->active, 3.5f);
    if ((p->done || p->note) && S.done != (p->done ? p->done : p->note))
        S.burst = 1; // something went well: a flash of light
    S.done = p->done ? p->done : p->note;
    S.burst = SDL_max(0.0f, S.burst - dt / 1.1f);
    walk(&S.small, p->failed && !p->busy, 9);
    walk(&S.wait, p->busy || p->wait, 10);
    int now = p->busy ? MENU : p->picking ? FLAGS : p->mod_menu ? MOD : MENU;
    for (int i = 0; i < N_PAGES; i++)
        walk(&S.page[i], i == now, i == now ? 12 : 22);

    lantern(p);
    status(p);
    text(BOLD, 24, TEXT, "Preterna", 64, 44);
    const char *mode = p->emummc ? VERSION "  ·  emuMMC" : VERSION "  ·  sysMMC";
    text(REGULAR, 16, DIM, mode, RIGHT + RIGHT_W - width(REGULAR, 16, mode), 50);

    float all = alpha; // the menu goes out to the left, and what it opens comes in from the right
    alpha = all * S.page[MENU];
    menu(p, RIGHT - 48 * (1 - S.page[MENU]));
    alpha = all * S.page[MOD];
    if (alpha > 0)
        mod_menu(p, RIGHT + 48 * (1 - S.page[MOD]));
    alpha = all * S.page[FLAGS];
    if (alpha > 0)
        flag_list(p, RIGHT + 48 * (1 - S.page[FLAGS]));
    alpha = all;
    question(p);
    S.ready = true;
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
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1"); // smooth pictures at any size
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
    SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);
    farol = picture(&a->farol, 320);
    llama = picture(&a->llama, 320);
    nucleo = picture(&a->nucleo, 320);
    glow = make_glow();
    return farol && llama && nucleo && glow && font(REGULAR, 16) && font(SEMIBOLD, 15) &&
           font(BOLD, 24);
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
