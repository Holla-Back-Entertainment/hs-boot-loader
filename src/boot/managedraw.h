// HS Boot Manage screens (320 x 240), drawn with the menu's theme. Drawing only: hsboot.c owns the input and
// the card (manage.h); a host renderer can call these the same way tools/render_menu.c calls bootdraw.h.
#ifndef HS_BOOT_MANAGE_DRAW_H
#define HS_BOOT_MANAGE_DRAW_H
#include "bootdraw.h"
#include "manage.h"

enum { MA_HIDE, MA_SHOW, MA_RESTORE, MA_REMOVE, MA_BACK };
static const char *const MA_LABEL[] = {"Hide from the menu", "Show in the menu", "Restore previous version", "Remove...", "Back"};
enum { MG_ROWS = 9 };

static void mg_head(const char *right) {
    th_reset();
    fill(0, 0, SCR_W, SCR_H, CO_BG);
    R(0, 0, SCR_W, HEAD_H, CO_HEAD);
    hs_chip(6, 5); R(0, HEAD_H, SCR_W, 2, CO_RULE);
    L(FS, 24, 5, 80, "HS BOOT", CO_ACCENT);
    RT(FS, 120, 5, 194, right, CO_INK3);
}

static void mg_rows(const char *const *label, const char *const *tag, const uint32_t *tagc, int n, int sel, int y0) {
    int first = n <= MG_ROWS || sel < MG_ROWS / 2 ? 0 : sel - MG_ROWS / 2;
    if (n > MG_ROWS && first > n - MG_ROWS) first = n - MG_ROWS;
    for (int i = first; i < n && i < first + MG_ROWS; i++) {
        int y = y0 + (i - first) * 16, on = i == sel;
        row(4, y, 312, 16, on);
        int vw = tag && tag[i][0] ? tw(FS, tag[i]) : 0;
        if (vw > 90) vw = 90;
        T(FM, 12, y + 1, 292 - vw, label[i], on ? CO_INK : CO_INK2);
        if (vw) T(FS, 308 - vw, y + 3, vw, tag[i], tagc ? tagc[i] : CO_INK3);
    }
}

static const char *mg_state(const MgEntry *e) {
    return e->locked ? "LOCKED" : e->unfinished ? "UNFINISHED" : e->hidden ? "HIDDEN" : "";
}

// The OS folders plus Back. note (may be "") is the last action's result; update = the card has the Update entry.
static void mg_draw_list(const MgEntry *e, int n, int sel, const char *note, int update) {
    static const char *label[MG_MAX + 1], *tag[MG_MAX + 1];
    static uint32_t tagc[MG_MAX + 1];
    mg_head("manage this card");
    for (int i = 0; i < n; i++) {
        label[i] = e[i].name; tag[i] = mg_state(&e[i]);
        tagc[i] = e[i].locked ? CO_INK3 : e[i].unfinished ? CO_MUTE : CO_AMBER;
    }
    label[n] = "Back to the menu"; tag[n] = ""; tagc[n] = CO_INK3;
    mg_rows(label, tag, tagc, n + 1, sel, 25);
    if (note[0]) C(FS, 0, 172, SCR_W, note, CO_ACCENT);
    else C(FS, 0, 172, SCR_W, "TURN or PADS pick    PUSH open", CO_INK3);
    surf(GUT, 190, SCR_W - 2 * GUT, 48, CO_SURF); box(GUT, 190, SCR_W - 2 * GUT, 48, CO_LINE);
    R(GUT, 190, 3, 48, CO_ACCENT);
    T(FS, 12, 196, 300, "New OSes and updates come from the", CO_INK2);
    T(FS, 12, 210, 300, update ? "HS Remote app, or a computer via Update." : "HS Remote app, or a computer.", CO_INK2);
    T(FS, 12, 224, 300, "The Sample has no internet.", CO_INK3);
}

// One OS: what it is, then its actions (MA_*).
static void mg_draw_actions(const MgEntry *e, const int *act, int na, int sel, const char *note) {
    char l[128];
    static const char *label[8];
    mg_head("manage");
    T(FM, 12, 28, 296, e->name, CO_INK);
    snprintf(l, sizeof l, "os/%s%s%s", e->id, e->version[0] ? "   " : "", e->version);
    T(FS, 12, 46, 296, l, CO_INK3);
    const char *why = e->locked ? "Locked: this card's launcher checks it." :
                      e->unfinished ? "An install did not finish. Hidden." :
                      e->hidden ? "Hidden from the menu." : "Shown in the menu.";
    T(FS, 12, 60, 296, why, e->locked ? CO_INK2 : e->unfinished ? CO_MUTE : CO_INK2);
    if (e->locked) T(FS, 12, 74, 296, "It cannot be hidden or removed here.", CO_INK3);
    for (int i = 0; i < na; i++) label[i] = MA_LABEL[act[i]];
    mg_rows(label, NULL, NULL, na, sel, 92);
    if (note[0]) C(FS, 0, 200, SCR_W, note, CO_MUTE);
    L(FS, 12, 224, 296, "TURN pick    PUSH do it", CO_INK3);
}

// Remove or restore, asked again. sel 0 = Cancel (the default), 1 = go.
static void mg_draw_confirm(const MgEntry *e, int what, int sel) {
    char l[96];
    static const char *label[2];
    mg_head(what == MA_REMOVE ? "remove" : "restore");
    snprintf(l, sizeof l, what == MA_REMOVE ? "Remove %s?" : "Restore %s?", e->name);
    T(FM, 12, 32, 296, l, what == MA_REMOVE ? CO_REC : CO_INK);
    if (what == MA_REMOVE) {
        snprintf(l, sizeof l, "Deletes os/%s and its backup.", e->id);
        T(FS, 12, 54, 296, l, CO_INK2);
        T(FS, 12, 68, 296, "This cannot be undone on the Sample.", CO_INK2);
    } else {
        T(FS, 12, 54, 296, "Puts back the files the last update changed.", CO_INK2);
        T(FS, 12, 68, 296, "The backup is used up: no second restore.", CO_INK2);
    }
    label[0] = "Cancel";
    label[1] = what == MA_REMOVE ? "Yes, remove it" : "Yes, restore it";
    mg_rows(label, NULL, NULL, 2, sel, 100);
    L(FS, 12, 224, 296, "TURN to the yes line, then PUSH", CO_INK3);
}

static void mg_draw_busy(const char *what) {
    mg_head("manage");
    surf(GUT, 104, SCR_W - 2 * GUT, 32, CO_SURF); box(GUT, 104, SCR_W - 2 * GUT, 32, CO_LINE);
    R(GUT, 104, 3, 32, CO_ACCENT);
    C(FM, 0, 112, SCR_W, what, CO_INK);
    C(FS, 0, 150, SCR_W, "Keep the card in and the power on", CO_INK3);
}

// The actions offered for an entry, Back last. Returns how many.
static int mg_actions(const MgEntry *e, int *act) {
    int n = 0;
    if (!e->locked) {
        if (!e->unfinished) act[n++] = e->hidden ? MA_SHOW : MA_HIDE;
        if (e->restorable) act[n++] = MA_RESTORE;
        act[n++] = MA_REMOVE;
    }
    act[n++] = MA_BACK;
    return n;
}
#endif
