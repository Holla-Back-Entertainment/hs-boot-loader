// D.S.B Boot picker: the graphical menu HS Boot shows first (boot.sh runs it; if it fails, the text menu
// `hsboot pick` takes over). Entries, order and the crash-aware default come from menu.c, the same code
// hsboot uses, so both menus always agree. Runs from /tmp (the card is noexec).
//   hsrecords pick <autorun> <state>                         menu on screen; prints id, start, folder, kind (4 lines)
//   hsrecords list <autorun> <state>                         entries, art and theme, no hardware
//   hsrecords simulate <autorun> <state> <hex midi>          feed panel bytes, print the choice on a push (exit 3: none)
//   hsrecords preview <autorun> <state> <out.ppm> <index> [records|sdcard]   one frame, 320x240 PPM
//   hsrecords show <autorun> <state> <index> [records|sdcard]                 that frame on the screen, no panel (lab)
// Themes (autorun/dsb-boot.conf, THEME=records or THEME=sdcard): one draw function each, everything else shared.
// SHIFT + encoder turn cycles the theme and saves it to the conf. Both themes share the same artwork lookup.
// Prepared labels fill the label circle. Covers and upstream images are fitted inside it without cropping.
// The power key asks "Power off?": B1 = No, B3 = Yes. Exit 0 = chosen, 2 = no screen/panel (boot.sh: text menu),
// 3 = power off (boot.sh shows "Shutting down" and powers the unit off).
#include <fcntl.h>
#include <linux/input.h>
#include <math.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include "../hw.h"
#include "../os/theme.h"
#include "../boot/menu.h"

#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 1024
#define STB_IMAGE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wtype-limits"
#include "vendor/stb/stb_image.h"
#pragma GCC diagnostic pop

#define RED 0xff2028u
#define IVORY 0xf4e8d3u
#define GREY 0x8b8d91u
#define AMBER 0xffb020u
#define BG 0x08090bu
#define LS 128                               // label art is kept at 128 x 128
#define ART_MAX_BYTES (1 << 20)
#define VS 256                               // the vinyl map

enum { TH_RECORDS, TH_SDCARD, TH_N };
static const char *THEME_KEY[TH_N] = {"records", "sdcard"};
static const char *THEME_NAME[TH_N] = {"RECORDS", "SD CARD"};

static Entry ent[MAX_ENTRIES];
static int art_checked[MAX_ENTRIES];
static const char *art_root;
static uint32_t *art[MAX_ENTRIES];           // ARGB, straight alpha; NULL = text label
static int n, sel, fallback, theme;
static unsigned char vinyl[VS * VS];         // grey level per pixel of a record, 0 = outside
static char conf[700];
static volatile sig_atomic_t quit;
static void on_sig(int s) { (void)s; quit = 1; }

// ---------- label art ----------
static uint32_t *art_load(const char *path, int prepared_label) {
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > ART_MAX_BYTES) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    unsigned char *buf = malloc((size_t)st.st_size);
    size_t got = buf ? fread(buf, 1, (size_t)st.st_size, f) : 0;
    fclose(f);
    int w = 0, h = 0, c = 0;
    unsigned char *px = NULL;
    if (got == (size_t)st.st_size && stbi_info_from_memory(buf, (int)got, &w, &h, &c) &&
        w >= 16 && h >= 16 && w <= STBI_MAX_DIMENSIONS && h <= STBI_MAX_DIMENSIONS && (!prepared_label || w == h))
        px = stbi_load_from_memory(buf, (int)got, &w, &h, &c, 4);
    free(buf);
    if (!px) { fprintf(stderr, "hsrecords: %s: unusable artwork PNG\n", path); return NULL; }
    uint32_t *out = calloc(LS * LS, sizeof *out);
    if (!out) { stbi_image_free(px); return NULL; }
    // For general images, fit the diagonal inside the circle to keep even the corners visible.
    double scale = LS * .84 / hypot(w, h);
    int dw = prepared_label ? LS : (int)round(w * scale), dh = prepared_label ? LS : (int)round(h * scale);
    int left = (LS - dw) / 2, top = (LS - dh) / 2, visible = 0;
    for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) {     // box filter down (or nearest up), premultiplied
        int x0 = x * w / dw, x1 = (x + 1) * w / dw, y0 = y * h / dh, y1 = (y + 1) * h / dh;
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        unsigned long s[4] = {0}, k = 0;
        for (int yy = y0; yy < y1; yy++) for (int xx = x0; xx < x1; xx++) {
            const unsigned char *p = px + ((size_t)yy * (size_t)w + (size_t)xx) * 4;
            for (int ch = 0; ch < 3; ch++) s[ch] += (unsigned long)p[ch] * p[3];
            s[3] += p[3]; k++;
        }
        double r = hypot(left + x + .5 - LS / 2., top + y + .5 - LS / 2.);
        double edge = LS * .45;
        double mask = r <= edge - .5 ? 1 : r >= edge + .5 ? 0 : edge + .5 - r;
        unsigned a = (unsigned)(s[3] / k * mask);
        uint32_t o = 0;
        if (s[3]) for (int ch = 0; ch < 3; ch++) o |= (uint32_t)(s[ch] / s[3]) << (16 - ch * 8);
        out[(top + y) * LS + left + x] = (uint32_t)a << 24 | o;
        visible |= a > 0;
    }
    stbi_image_free(px);
    if (!visible) { free(out); return NULL; }
    return out;
}

// Match known project names without asking users to rename an author's OS folder.
static void art_key(const char *name, char *key, size_t size) {
    size_t count = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p && count + 1 < size; p++) {
        if (*p >= 'A' && *p <= 'Z') key[count++] = (char)(*p + 'a' - 'A');
        else if ((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9')) key[count++] = (char)*p;
    }
    key[count] = 0;
}

static const char *community_cover(const Entry *entry) {
    static const struct { const char *key, *cover; } covers[] = {
        {"dsb", "dsb"}, {"dsbos", "dsb"},
        {"melodee", "melodee"}, {"melodeesample", "melodee"},
        {"melodeempcsample", "melodee"}, {"sxl", "sxl"}, {"mpcsxl", "sxl"},
        {"sampqol", "sampqol"}, {"sampqolos", "sampqol"},
        {"mpcsimple", "mpc-simple"}, {"mpc600s", "mpc-600-s"},
        {"rhythmer", "rhythmer-os"}, {"rhythmeros", "rhythmer-os"},
        {"ammod", "am-mod"}, {"gridzilla", "gridzilla"}, {"gridzilla14", "gridzilla"},
        {"maiaos", "maiaos"}, {"tapeworkshop", "tape-workshop"},
        {"beattrain", "beat-train"}, {"hstools", "hs-tools"},
        {"dfos", "dfos"}, {"hdslaveos", "hdslaveos"},
        {"mpctracker", "mpc-tracker"}, {"mpcsampletracker", "mpc-tracker"},
        {"kaosample", "kaosample"}, {"kaosamplebeta", "kaosample"},
        {"mpcminimod", "mpc-minimod"}, {"minimod", "mpc-minimod"},
        {"ember8", "ember-8"}, {"console", "console"},
        {"consolempc", "console"}, {"epicycle", "epicycle"},
    };
    char id[sizeof entry->id], name[sizeof entry->name];
    art_key(entry->id, id, sizeof id);
    art_key(entry->name, name, sizeof name);
    for (size_t i = 0; i < sizeof covers / sizeof covers[0]; i++)
        if (!strcmp(id, covers[i].key) || !strcmp(name, covers[i].key)) return covers[i].cover;
    return NULL;
}

static uint32_t *entry_art(const char *autorun, const Entry *entry) {
    uint32_t *pixels = entry->art[0] ? art_load(entry->art, 1) : NULL;
    if (!pixels && !strcmp(entry->id, "qol-info")) {
        char logo[sizeof entry->art];
        if ((size_t)snprintf(logo, sizeof logo, "%s/boot/art/qol-info.png", autorun) < sizeof logo)
            pixels = art_load(logo, 0);
    }
    if (pixels || entry->kind == KIND_BUILTIN) return pixels;
    char path[sizeof entry->art];
    if ((size_t)snprintf(path, sizeof path, "%s/dsb-cover.png", entry->dir) < sizeof path)
        pixels = art_load(path, 0);
    if (!pixels && (size_t)snprintf(path, sizeof path, "%s/boot/art/%s.png", autorun, entry->id) < sizeof path)
        pixels = art_load(path, 0);
    if (!pixels && strlen(entry->id) == 4 && entry->id[0] == 'h' && entry->id[1] == 's' &&
        entry->id[2] >= '0' && entry->id[2] <= '9' && entry->id[3] >= '0' && entry->id[3] <= '9' &&
        (size_t)snprintf(path, sizeof path, "%s/boot/art/hs-%s.png", autorun, entry->id + 2) < sizeof path)
        pixels = art_load(path, 0);
    const char *const candidates[] = {"icon.png", "sampleboot.png", "splash-screen.png"};
    for (size_t i = 0; !pixels && i < sizeof candidates / sizeof candidates[0]; i++)
        if ((size_t)snprintf(path, sizeof path, "%s/%s", entry->dir, candidates[i]) < sizeof path)
            pixels = art_load(path, 0);
    const char *cover = pixels ? NULL : community_cover(entry);
    if (cover && (size_t)snprintf(path, sizeof path, "%s/boot/art/%s.png", autorun, cover) < sizeof path)
        pixels = art_load(path, 0);
    return pixels;
}

// ---------- shared pixels ----------
static void blend(int x, int y, uint32_t c, unsigned a) { dot(x, y, c, a > 255 ? 255 : a); }
static uint32_t art_over(uint32_t bg, const uint32_t *a, double u, double v) {
    int x = (int)(u * LS), y = (int)(v * LS);
    if (x < 0 || y < 0 || x >= LS || y >= LS) return bg;
    uint32_t p = a[y * LS + x], rgb = p & 0xFFFFFF, opacity = p >> 24;
    if (!opacity) return bg;
    return opacity == 255 ? rgb : mix(bg, rgb, opacity);
}
// text centred at cx, only when it fits whole on screen and in w (labels on small records stay plain)
static void label_text(int cx, int y, int w, const char *s, uint32_t c) {
    char b[48]; snprintf(b, sizeof b, "%s", s);
    const HsFont *f = tw(FM, b) <= w ? FM : FS;
    char t[52] = "";
    const char *out = b;
    if (tw(f, b) > w) {                                             // trimmed names end in ".." so the cut reads as one
        for (int k = (int)strlen(b); k > 0; ) {
            b[--k] = 0;
            snprintf(t, sizeof t, "%s..", b);
            if (tw(f, t) <= w) break;
            t[0] = 0;
        }
        out = t;
    }
    int tw_ = tw(f, out), x = cx - tw_ / 2;
    if (!out[0] || x < 0 || x + tw_ > SCR_W || y < 0 || y + f->h > SCR_H) return;
    tx(f, x, y, out, c);
}
static void circle(double cx, double cy, double r, uint32_t c) {
    double outer = (r + .5) * (r + .5), inner = (r - .5) * (r - .5);
    for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
        for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
            double dx = x + .5 - cx, dy = y + .5 - cy;
            double d2 = dx * dx + dy * dy;
            if (d2 < outer)
                blend(x, y, c, d2 <= inner ? 255 : (unsigned)((r + .5 - sqrt(d2)) * 255));
        }
}

static void make_vinyl(void) {                                      // grooves, a sheen and a rim; no centre hole
    for (int y = 0; y < VS; y++) for (int x = 0; x < VS; x++) {
        double xx = x + .5 - VS / 2., yy = y + .5 - VS / 2., r = hypot(xx, yy), a = atan2(yy, xx);
        double v = 0;
        if (r <= VS / 2. - 1) {
            double hl = cos(2 * (a - .68)); hl = hl > 0 ? pow(hl, 10) : 0;
            v = 17 + hl * 57 + (sin(r * 9.5) + 1) * 3 + sin(r * 3.2) * 2;
            if (r > VS / 2. - 3) v = 66;
        }
        vinyl[y * VS + x] = (unsigned char)(v < 1 && r <= VS / 2. - 1 ? 1 : v);
    }
}

// ---------- theme: records ----------
static void draw_record(int i, double cx, double cy, double d, int active) {
    double r = d / 2, lr = r * .64, half = lr / .9;                  // label radius; the art's 0.9 circle fills it
    double rim2 = r * r, label2 = lr * lr, label_edge2 = (lr - 1.5) * (lr - 1.5);
    if (active) circle(cx, cy, r + 2, RED);
    for (int y = (int)(cy - r); y <= (int)(cy + r); y++)
        for (int x = (int)(cx - r); x <= (int)(cx + r); x++) {
            if (x < 0 || y < 0 || x >= SCR_W || y >= SCR_H) continue;
            double dx = x + .5 - cx, dy = y + .5 - cy;
            double dist2 = dx * dx + dy * dy;
            if (dist2 > rim2) continue;
            int vx = (int)((dx / d + .5) * VS), vy = (int)((dy / d + .5) * VS);
            if (vx < 0 || vy < 0 || vx >= VS || vy >= VS || !vinyl[vy * VS + vx]) continue;
            unsigned g = vinyl[vy * VS + vx];
            uint32_t c = (uint32_t)(g << 16 | g << 8 | (g + 1));
            if (dist2 < label2) {
                c = art[i] ? 0x101114u : 0x1d1e22u;                  // the label: art over near-black, or a plain label
                if (dist2 > label_edge2) c = 0x2a2b30u;
                if (art[i]) c = art_over(c, art[i], dx / (2 * half) + .5, dy / (2 * half) + .5);
            }
            screen[y][x] = c;
        }
    if (!art[i] && d >= 96) {                                        // text label: the name (and sub-line) centred
        label_text((int)cx, (int)(cy - (ent[i].version[0] ? 10 : 5)), (int)(lr * 1.7), ent[i].name, IVORY);
        if (ent[i].version[0]) label_text((int)cx, (int)cy + 3, (int)(lr * 1.6), ent[i].version, GREY);
    }
}

// ---------- theme: SD card ----------
static void draw_sdcard(int i, double cx, double cy, double d, int active) {
    double w = d * .76, h = d * .94, x0 = cx - w / 2, y0 = cy - h / 2, notch = w * .24;
    double s = w * .80, sx = cx - s / 2, sy = y0 + h - s - w * .10; // the sticker: square, low on the card
    for (int pass = active ? 0 : 1; pass < 2; pass++) {              // pass 0: the red outline, 2 px out
        double g = pass ? 0 : 2;
        for (int y = (int)(y0 - g); y < (int)(y0 + h + g); y++)
            for (int x = (int)(x0 - g); x < (int)(x0 + w + g); x++) {
                if (x < 0 || y < 0 || x >= SCR_W || y >= SCR_H) continue;
                double lx = x + .5 - (x0 - g), ly = y + .5 - (y0 - g), ww = w + 2 * g;
                if (lx > ww - (notch + g) + ly) continue;               // the cut corner, top right
                if (!pass) { screen[y][x] = RED; continue; }
                uint32_t c = 0x1b1c20u;
                if (lx < 1.5 || ly < 1.5 || lx > ww - 1.5 || ly > h - 1.5 || lx > ww - notch + ly - 2) c = 0x34353cu;   // the edge
                if (ly > h * .07 && ly < h * .16 && lx > w * .1 && lx < w * .62 && (int)(lx / 3) % 2) c = 0x2a2b31u;  // grip ridges
                double ux = x + .5 - sx, uy = y + .5 - sy;
                if (ux >= 0 && uy >= 0 && ux < s && uy < s) {
                    c = art[i] ? 0x101114u : 0xece3d2u;               // the sticker: dark under art, ivory under a name
                    if (art[i]) c = art_over(c, art[i], ux / s, uy / s);
                }
                screen[y][x] = c;
            }
    }
    if (!art[i] && d >= 96) {
        label_text((int)cx, (int)(sy + s / 2 - (ent[i].version[0] ? 10 : 5)), (int)(s - 6), ent[i].name, 0x16171au);
        if (ent[i].version[0]) label_text((int)cx, (int)(sy + s / 2 + 3), (int)(s - 6), ent[i].version, 0x5a5b60u);
    }
}

static void (*const DRAW[TH_N])(int, double, double, double, int) = {draw_record, draw_sdcard};

// ---------- shared frame ----------
static double wrap(double v) { while (v > n / 2.) v -= n; while (v < -n / 2.) v += n; return v; }
static char note_[40]; static long note_until;
static int asking;                                                   // the power key was pressed: "Power off?" is up

static void draw_dsb_loading(void) {
    char path[800];
    unsigned char png[32768];
    int w, h, channels;
    th_reset();
    fill(0, 0, SCR_W, SCR_H, 0x121212);
    unsigned char *logo = NULL;
    int len = snprintf(path, sizeof path, "%s/boot/art/dsb-loading.png", art_root);
    FILE *f = len > 0 && (size_t)len < sizeof path ? fopen(path, "rb") : NULL;
    if (f) {
        size_t n = fread(png, 1, sizeof png, f);
        fclose(f);
        if (n < sizeof png && stbi_info_from_memory(png, (int)n, &w, &h, &channels) && w == 248 && h == 75)
            logo = stbi_load_from_memory(png, (int)n, &w, &h, &channels, 3);
    }
    if (logo) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const unsigned char *p = logo + 3 * (y * w + x);
            screen[59 + y][(SCR_W - w) / 2 + x] = (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
        }
        stbi_image_free(logo);
    } else C(FM, 0, 92, SCR_W, "D.S.B PRO", IVORY);
    C(FM, 0, 163, SCR_W, "LOADING IN PROGRESS", IVORY);
    C(FS, 0, 189, SCR_W, "PLEASE WAIT - NO INPUT NEEDED", GREY);
}

static void render(double pos, int countdown, int loading) {
    if (loading && !strcmp(ent[sel].id, "dsb-os")) {
        draw_dsb_loading();
        return;
    }
    static int vinyl_ready;
    if (theme == TH_RECORDS && !vinyl_ready) {
        make_vinyl();
        vinyl_ready = 1;
    }
    th_reset();
    fill(0, 0, SCR_W, SCR_H, BG);
    T(FM, 8, 6, 120, "Main Menu", IVORY);
    RT(FS, 196, 8, 116, THEME_NAME[theme], GREY);
    R(8, 24, 304, 1, 0x28282bu);
    double rel[MAX_ENTRIES]; int order[MAX_ENTRIES];
    for (int i = 0; i < n; i++) { rel[i] = wrap(i - pos); order[i] = i; }
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++)      // back to front: neighbours never cover the selection
        if (fabs(rel[order[i]]) < fabs(rel[order[j]])) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    for (int k = 0; k < n; k++) {
        int i = order[k]; double a = fabs(rel[i]);
        if (a > 2.7) continue;
        if (!art_checked[i]) {
            art[i] = entry_art(art_root, &ent[i]);
            art_checked[i] = 1;
        }
        double dx = a < 1 ? a * 88 : 88 + (a - 1) * 57, size = a < 1 ? 148 - a * 36 : 112 - (a - 1) * 24;
        int shape = !strcmp(ent[i].id, ID_SD_ACCESS) ? TH_SDCARD : theme;
        DRAW[shape](i, 160 + (rel[i] < 0 ? -dx : dx), 104, size, i == sel);
    }
    if (asking) {                                                    // the power question takes the name lines
        C(FM, 8, 182, 304, "POWER OFF?", RED);
        C(FS, 8, 199, 304, "B3 YES  /  B1 NO", IVORY);
        R(4, 225, 312, 1, RED);
        L(FS, 8, 228, 150, "B1 NO", IVORY);
        RT(FS, 162, 228, 150, "B3 YES", RED);
        return;
    }
    C(FM, 8, 182, 304, ent[sel].name, IVORY);
    if (loading) C(FS, 8, 199, 304, "STARTING...", RED);
    else if (note_[0] && now_ms() < note_until) C(FS, 8, 199, 304, note_, RED);
    else if (fallback && !strcmp(ent[sel].id, ID_STOCK)) C(FS, 8, 199, 304, "Last OS crashed twice: Stock", AMBER);
    else if (ent[sel].version[0]) C(FS, 8, 199, 304, ent[sel].version, GREY);
    double step = n > 1 && 11. * (n - 1) > 296 ? 296. / (n - 1) : 11;
    for (int i = 0; i < n; i++) circle(160 + (i - (n - 1) / 2.) * step, 217, step < 6 ? 1.6 : 2.2, i == sel ? RED : 0x55565au);
    R(4, 225, 312, 1, RED);
    L(FS, 8, 228, 214, "TURN BROWSE  SHIFT+TURN THEME", IVORY);
    char b[24];
    if (countdown > 0) snprintf(b, sizeof b, "PUSH BOOT %d", countdown); else snprintf(b, sizeof b, "PUSH BOOT");
    RT(FS, 228, 228, 84, b, IVORY);
}

// ---------- settings: autorun/dsb-boot.conf ----------
static int theme_read(void) {
    FILE *f = fopen(conf, "r");
    if (!f) return TH_RECORDS;
    char line[256]; int t = TH_RECORDS;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (strncmp(line, "THEME=", 6)) continue;
        for (int k = 0; k < TH_N; k++) if (!strcmp(line + 6, THEME_KEY[k])) t = k;
    }
    fclose(f);
    return t;
}
static int theme_save(int t) {                                       // keeps every other line; tmp, fsync, rename
    char old[4096] = "", tmp[720], out[4400];
    FILE *f = fopen(conf, "r");
    if (f) { size_t k = fread(old, 1, sizeof old - 1, f); old[k] = 0; fclose(f); }
    size_t o = 0; int put = 0;
    for (char *l = old, *e; *l; l = e) {
        e = strchr(l, '\n'); e = e ? e + 1 : l + strlen(l);
        if (!strncmp(l, "THEME=", 6)) { if (!put) o += (size_t)snprintf(out + o, sizeof out - o, "THEME=%s\n", THEME_KEY[t]); put = 1; continue; }
        o += (size_t)snprintf(out + o, sizeof out - o, "%.*s%s", (int)(e - l), l, e[-1] == '\n' ? "" : "\n");
        if (o >= sizeof out - 64) break;
    }
    if (!put) o += (size_t)snprintf(out + o, sizeof out - o, "THEME=%s\n", THEME_KEY[t]);
    snprintf(tmp, sizeof tmp, "%s.tmp", conf);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { perror(tmp); return -1; }
    int bad = write(fd, out, o) != (ssize_t)o || fsync(fd);
    if (close(fd)) bad = 1;
    if (bad || rename(tmp, conf)) { perror(conf); unlink(tmp); return -1; }
    return 0;
}

// ---------- input: the same panel messages as hsboot, plus SHIFT ----------
#define SHIFT_NOTE 49
#define PUSH_NOTE 111
#define ENC_CC 100
static const unsigned char PAD_NOTES[16] = {37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53};
#define B1_NOTE 12
#define B3_NOTE 14
static int shift;
// one complete message: 1 = push (start), 3 = power off confirmed, sets *moved when the screen must change
static int handle(const unsigned char *m, int *moved) {
    int st = m[0] & 0xF0, ch = m[0] & 0x0F, on = st == 0x90 && m[2];
    if ((st == 0x90 || st == 0x80) && ch == 0 && m[1] == SHIFT_NOTE) { shift = on; return 0; }
    if (asking) {                                                    // only the answer counts while the question is up
        if (on && ch == 0 && m[1] == B3_NOTE) return 3;
        if (on && ch == 0 && m[1] == B1_NOTE) { asking = 0; *moved = 1; }
        return 0;
    }
    if (st == 0xB0 && ch == 0 && m[1] == ENC_CC) {
        int d = m[2] < 64 ? m[2] : m[2] - 128;
        if (!d) return 0;
        if (shift) {
            theme = (theme + (d > 0 ? 1 : TH_N - 1)) % TH_N;
            if (theme_save(theme)) snprintf(note_, sizeof note_, "THEME %s (NOT SAVED)", THEME_NAME[theme]);
            else snprintf(note_, sizeof note_, "THEME: %s", THEME_NAME[theme]);
            note_until = now_ms() + 1500;
        } else sel = (sel + (d > 0 ? 1 : -1) + n) % n;
        *moved = 1;
        return 0;
    }
    if (on && ch == 0 && m[1] == PUSH_NOTE) {
        if (strcmp(ent[sel].id, "qol-info")) return 1;
        snprintf(note_, sizeof note_, "Needs 1.3.0.12 - turn to go back");
        note_until = now_ms() + 4000;
        *moved = 1;
        return 0;
    }
    if (on && ch == 9 && m[2] >= 12)
        for (int p = 0; p < 16 && p < n; p++) if (PAD_NOTES[p] == m[1]) { sel = p; *moved = 1; }
    return 0;
}

static void choice(void) { printf("%s\n%s\n%s\n%s\n", ent[sel].id, ent[sel].start, ent[sel].dir, kind_name(ent[sel].kind)); }
static void lights(int off) {
    for (int p = 0; p < 16; p++) {
        if (off || p >= n) pad_colour(p, 0, 0, 0);
        else if (p == sel) pad_colour(p, 127, 8, 10);               // DSB red
        else pad_colour(p, 10, 8, 10);
    }
}

static int ppm(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return 2;
    fprintf(f, "P6\n320 240\n255\n");
    for (int y = 0; y < SCR_H; y++) for (int x = 0; x < SCR_W; x++) {
        unsigned char p[3] = {(unsigned char)(screen[y][x] >> 16), (unsigned char)(screen[y][x] >> 8), (unsigned char)screen[y][x]};
        if (fwrite(p, 1, 3, f) != 3) { fclose(f); return 2; }
    }
    return fclose(f) ? 2 : 0;
}

// The power key: stock's app reads the PMIC key itself; with stock stopped, nobody else does (same search as HS 25).
static int power_open(void) {
    char path[32], name[64];
    for (int i = 0; i < 8; i++) {                                    // the node's number is not fixed: find it by name
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        int f = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (f < 0) continue;
        if (ioctl(f, EVIOCGNAME(sizeof name), name) > 0 && (strstr(name, "pwrkey") || !strcmp(name, "gpio-keys"))) return f;
        close(f);
    }
    fprintf(stderr, "hsrecords: no power key found\n");
    return -1;
}
static int power_pressed(int fd) {
    struct input_event e; int hit = 0;
    while (read(fd, &e, sizeof e) == (ssize_t)sizeof e) hit |= e.type == EV_KEY && e.code == KEY_POWER && e.value == 1;
    return hit;
}

static int pick(void) {
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGPIPE, SIG_IGN);
    if (getenv("HSBOOT_HEADLESS")) { choice(); return 0; }
    for (int i = 0; i < 20 && (panel = open_card("Control Surface")) < 0; i++) poll(NULL, 0, 100);
    if (panel < 0 || fb_open() < 0) { fprintf(stderr, "hsrecords: no panel or screen\n"); return 2; }
    panel_init();
    const char *t = getenv("HSBOOT_TIMEOUT"), *na = getenv("HSBOOT_NOAUTO");
    long secs = t ? atol(t) : 5; if (secs < 0) secs = 0; if (secs > 60) secs = 60;
    int noauto = na && na[0];
    int autostart = secs > 0 && !noauto;
    const char *tb = getenv("HSBOOT_TIMEOUT_BROWSE");   // quiet seconds after browsing starts before the shown entry starts (20; 0 = wait for a pick)
    long browse_ms = (tb ? atol(tb) : 20) * 1000;
    long t0 = now_ms(), anim = t0, deadline = t0 + secs * 1000;
    if (browse_ms < 0) browse_ms = 0;
    double pos = sel, from = sel, drawn = -1000;
    int target = sel, drawn_cd = -1, drawn_sel = -1, drawn_theme = -1, drawn_note = 0, drawn_ask = 0, off = 0;
    int pwr = power_open();
    MidiIn in = {0};
    lights(0);
    while (!quit && !off) {
        long now = now_ms();
        double k = (now - anim) / 180.; if (k > 1) k = 1;
        pos = from + wrap(target - from) * (1 - pow(1 - k, 3));
        int cd = autostart ? (int)((deadline - now + 999) / 1000) : 0;
        if (autostart && cd <= 0) break;
        int noting = note_[0] && now < note_until;
        if (fabs(pos - drawn) > .005 || cd != drawn_cd || sel != drawn_sel || theme != drawn_theme || noting != drawn_note ||
            asking != drawn_ask) {
            render(pos, cd, 0); fb_flush();
            drawn = pos; drawn_cd = cd; drawn_sel = sel; drawn_theme = theme; drawn_note = noting; drawn_ask = asking;
        }
        struct pollfd q[2] = {{panel, POLLIN, 0}, {pwr, POLLIN, 0}};
        if (poll(q, pwr < 0 ? 1 : 2, k < 1 ? 16 : 100) <= 0) continue;
        if (pwr >= 0 && q[1].revents && power_pressed(pwr) && !asking) { asking = 1; autostart = 0; }
        if (!(q[0].revents & POLLIN)) continue;
        unsigned char b[256]; ssize_t r = read(panel, b, sizeof b);
        int moved = 0, go = 0;
        for (ssize_t i = 0; i < r; i++) if (midi_feed(&in, b[i])) {
            int h = handle(in.m, &moved);
            if (h == 3) off = 1; else if (h) go = 1;
        }
        if (moved) { autostart = !noauto && browse_ms > 0 && !asking; deadline = now_ms() + browse_ms; from = pos; target = sel; anim = now_ms(); lights(0); }
        if (go) break;
    }
    if (pwr >= 0) close(pwr);
    lights(1);
    if (off) { fprintf(stderr, "hsrecords: power off\n"); return 3; }
    if (quit) return 2;
    render(sel, 0, 1); fb_flush();
    if (!strcmp(ent[sel].id, "dsb-os") && screen_keep_frame(&drm_panel) == 0)
        fprintf(stderr, "hsrecords: retained the D.S.B Pro startup frame\n");
    choice();
    fprintf(stderr, "hsrecords: chose %s (theme %s)\n", ent[sel].id, THEME_KEY[theme]);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: hsrecords pick|list <autorun> <state> | simulate <autorun> <state> <hex midi> | "
                        "preview <autorun> <state> <out.ppm> <index> [records|sdcard] | show <autorun> <state> <index> [theme]\n");
        return 2;
    }
    const char *mode = argv[1], *autorun = argv[2];
    BootState st; state_load(argv[3], &st);
    n = entries_load(autorun, ent, MAX_ENTRIES);
    if (n > 0 && n < MAX_ENTRIES && getenv("HSBOOT_QOL_INFO")) {
        ent[n] = ent[n - 1];  // Keep Stock last.
        ent[n - 1] = (Entry){.id="qol-info", .name="SampQOL OS 0.4.0", .version="Requires firmware 1.3.0.12"};
        n++;
    }
    sel = boot_default(ent, n, &st, &fallback);
    if (!strcmp(ent[sel].id, "qol-info")) sel = 0;
    if ((size_t)snprintf(conf, sizeof conf, "%s/dsb-boot.conf", autorun) >= sizeof conf) return 2;
    theme = theme_read();
    art_root = autorun;
    if (!strcmp(mode, "list")) {
        for (int i = 0; i < n; i++) {
            uint32_t *pixels = entry_art(autorun, &ent[i]);
            printf("%c %s|%s|%s|%s|%s\n", i == sel ? '*' : ' ', ent[i].id, ent[i].name, ent[i].version, kind_name(ent[i].kind),
                   pixels ? "art" : "text");
            free(pixels);
        }
        printf("theme %s\n", THEME_KEY[theme]);
        return 0;
    }
    if (!strcmp(mode, "simulate") && argc == 5) {
        MidiIn in = {0}; int moved = 0;
        for (const char *p = argv[4]; *p; ) {
            while (*p == ' ' || *p == ',') p++;
            if (!*p) break;
            if (!strncmp(p, "pw", 2)) { asking = 1; p += 2; continue; }   // "pw" = a power key press
            char *e; long v = strtol(p, &e, 16);
            if (e == p || v < 0 || v > 255) return 2;
            int h = midi_feed(&in, (unsigned char)v) ? handle(in.m, &moved) : 0;
            if (h == 3) { printf("poweroff\n"); return 0; }
            if (h) { choice(); return 0; }
            p = e;
        }
        return 3;
    }
    int show = !strcmp(mode, "show") && (argc == 5 || argc == 6);
    if (show || (!strcmp(mode, "preview") && (argc == 6 || argc == 7))) {
        int a = show ? 4 : 5, i = atoi(argv[a]);
        if (i < 0 || i >= n) return 2;
        sel = i;
        if (argc == a + 2) { theme = -1; for (int k = 0; k < TH_N; k++) if (!strcmp(argv[a + 1], THEME_KEY[k])) theme = k; if (theme < 0) return 2; }
        asking = getenv("HSRECORDS_ASK") != NULL;                        // preview the power question (checks)
        render(sel, 5, getenv("HSRECORDS_LOADING") != NULL);
        if (th_faults) { fprintf(stderr, "hsrecords: %d layout faults\n", th_faults); return 4; }
        if (!show) return ppm(argv[4]);
        if (fb_open() < 0) return 2;
        fb_flush();
        return 0;
    }
    if (!strcmp(mode, "pick")) return pick();
    return 2;
}
