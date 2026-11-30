// HS Boot: the menu screen, drawn with the HS-D.S.B theme (src/os/theme.h). Drawing only: hsboot.c
// owns the logic and flushes `screen`; check-ui renders the same function into docs/hs-os-ui/.
#ifndef HS_BOOT_DRAW_H
#define HS_BOOT_DRAW_H
#include "../os/theme.h"
#include "../os/dsb_logo.h"
#include "menu.h"

// Project the two faces onto the panel. The visible width follows a turn
// around the vertical axis, with a shaded edge to give each object depth.
static void boot_media(int cx, int phase, int card, int selected) {
    static const int width[] = {32, 31, 28, 23, 16, 8, 2, 8, 16, 23, 28, 31};
    int half = width[phase % 12];
    int reverse = phase >= 6 && phase < 18;
    uint32_t accent = selected ? CO_ACCENT : CO_INK3;
    for (int y = -32; y <= 32; y++) {
        for (int x = -half; x <= half; x++) {
            int u = x * 32 / half;
            if (reverse) u = -u;
            int radius = u * u + y * y;
            uint32_t color = CO_SURF;
            if (card) {
                if (u < -26 || u > 26 || y < -29 || y > 29 || (u > 14 && y < u - 43)) continue;
                if (u == -26 || u == 26 || y == 29) color = CO_LINE;
                else if (reverse && y < -12 && u >= -18 && u < 20 && (u + 18) % 7 < 4) color = accent;
                else if (!reverse && y >= -7 && y <= 20 && u > -20 && u < 20) color = accent;
            } else {
                if (radius > 1024) continue;
                if (radius <= 6) color = CO_BG;
                else if (radius < 126) color = accent;
                else if ((radius / 40) % 3 == 0 || radius > 930) color = CO_LINE;
            }
            R(cx + x, 99 + y, 1, 1, color);
        }
    }
}

enum { CAROUSEL_STEPS = 8, CAROUSEL_SPACING = 106 };

static void boot_carousel(const Entry *ent, int n, int sel, int phase, int slide) {
    for (int offset = -2; offset <= 2; offset++) {
        int item = (sel + offset + n * 2) % n;
        if (n == 1 && offset != 0) continue;
        if (n == 2 && offset != 0 && offset != (slide < 0 ? -1 : 1)) continue;
        int x = SCR_W / 2 + offset * CAROUSEL_SPACING + slide;
        if (x < -32 || x > SCR_W + 32) continue;
        int sd_access = !strcmp(ent[item].id, ID_SD_ACCESS);
        int angle = sd_access ? 0 : offset == 0 ? phase : 4;
        boot_media(x, angle, sd_access || item % 2, offset == 0);
    }
    C(FM, 32, 145, 256, ent[sel].name, CO_INK);
    C(FS, 32, 165, 256, ent[sel].version, CO_INK3);
    for (int i = 0; i < n; i++)
        R((SCR_W - 8 * n) / 2 + i * 8, 181, 4, 2, i == sel ? CO_ACCENT : CO_LINE);
}

static void boot_draw(const Entry *ent, int n, int sel, int fallback, int countdown, int starting, int phase, int slide) {
    char l[64];
    th_reset();
    fill(0, 0, SCR_W, SCR_H, CO_BG);
    R(0, 0, SCR_W, HEAD_H, CO_HEAD);
    hs_chip(6, 5); R(0, HEAD_H, SCR_W, 2, CO_RULE);                  // the console header and its red rule
    L(FS, 24, 5, 80, "HS BOOT", CO_ACCENT);
    RT(FS, 120, 5, 194, "pick what runs", CO_INK3);
    enum { ROWS = 10 };                                              // rows on one screen; a longer list scrolls with the selection
    int first = n <= ROWS || sel < ROWS / 2 ? 0 : sel - ROWS / 2;
    if (n > ROWS && first > n - ROWS) first = n - ROWS;
    if (phase >= 0) boot_carousel(ent, n, sel, phase, slide);
    else for (int i = first; i < n && i < first + ROWS; i++) {
        int y = 25 + (i - first) * 16, on = i == sel;
        row(4, y, 312, 16, on);
        snprintf(l, sizeof l, "%d", i + 1);
        RT(FS, 8, y + 3, 16, l, on ? CO_ACCENT : CO_INK3);
        int vw = ent[i].version[0] ? tw(FS, ent[i].version) : 0;      // the version from os.json, right-aligned, at most 72 px
        if (vw > 72) vw = 72;
        T(FM, 32, y + 1, 272 - vw, ent[i].name, on ? CO_INK : CO_INK2);
        if (vw) T(FS, 312 - vw, y + 3, vw, ent[i].version, CO_INK3);
    }
    if (fallback) { icon(IC_MUTE, 8, 192, CO_MUTE); L(FM, 22, 189, 290, "Last OS crashed twice: Stock", CO_MUTE); }
    surf(GUT, 206, SCR_W - 2 * GUT, 32, CO_SURF); box(GUT, 206, SCR_W - 2 * GUT, 32, CO_LINE);
    if (starting) snprintf(l, sizeof l, "Starting %s", ent[sel].name);
    else if (countdown > 0) snprintf(l, sizeof l, "%s in %d", ent[sel].name, countdown);
    else snprintf(l, sizeof l, "Push the encoder to start");
    if (countdown > 0 && !starting) {                                // the countdown as a cyan ring of seconds left
        arc(298.5f, 222.5f, 11, 3, -180, 180, CO_LINE);
        arc(298.5f, 222.5f, 11, 3, -180, -180 + 72.f * (countdown > 5 ? 5 : countdown), CO_ACCENT);
    }
    T(FM, 12, 208, 270, l, starting ? CO_ACCENT : CO_INK);
    L(FS, 12, 224, 270, "TURN or PADS pick    PUSH start", CO_INK3);
}
// Loading / shutting-down screen: the console header, the DRUMS SAMPLE BASS mark and Henry Skillz byline,
// then the status in a charcoal panel ("Loading D.S.B", "Shutting down"). Stays on the glass until the next
// OS draws (or the power goes), so it covers every gap. title may be "": the status stands alone.
static void boot_splash(const char *title, const char *status) {
    char l[96];
    th_reset();
    fill(0, 0, SCR_W, SCR_H, CO_BG);
    R(0, 0, SCR_W, HEAD_H, CO_HEAD);
    hs_chip(6, 5); R(0, HEAD_H, SCR_W, 2, CO_RULE);
    L(FS, 24, 5, 80, "HS BOOT", CO_ACCENT);
    alpha_mask(&logo_l[0][0], LOGO_L_W, LOGO_L_H, 160 - LOGO_L_W / 2, 36, 1, CO_INK);   // DRUMS SAMPLE BASS
    R(SCR_W / 2 - 24, 118, 48, 2, CO_ACCENT);
    C(FS, 0, 126, SCR_W, "B Y   H E N R Y   S K I L L Z", CO_INK2);
    snprintf(l, sizeof l, "%s%s%s", status, title[0] ? " " : "", title);
    int sw = tw(FM, l); if (sw > SCR_W - 2 * GUT - 16) sw = SCR_W - 2 * GUT - 16;
    surf(GUT, 160, SCR_W - 2 * GUT, 32, CO_SURF); box(GUT, 160, SCR_W - 2 * GUT, 32, CO_LINE);
    R(GUT, 160, 3, 32, CO_ACCENT);
    T(FM, (SCR_W - sw) / 2, 168, sw, l, CO_INK);
    checker(0, 228, SCR_W, 12, 6, CO_INK, CO_BG);                    // the checker hem, as on the D.S.B loading screen
}
#endif
