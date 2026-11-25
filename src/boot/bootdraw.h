// HS Boot: the menu screen, drawn with the HS-D.S.B theme (src/os/theme.h). Drawing only: hsboot.c
// owns the logic and flushes `screen`; check-ui renders the same function into docs/hs-os-ui/.
#ifndef HS_BOOT_DRAW_H
#define HS_BOOT_DRAW_H
#include "../os/theme.h"
#include "../os/dsb_logo.h"
#include "menu.h"

static void boot_draw(const Entry *ent, int n, int sel, int fallback, int countdown, int starting) {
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
    for (int i = first; i < n && i < first + ROWS; i++) {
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
