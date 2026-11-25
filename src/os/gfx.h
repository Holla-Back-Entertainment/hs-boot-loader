// HS-D.S.B value graphics: parameters drawn as pictures, the number a small readout beside them.
// Included at the end of theme.h (uses its tokens and primitives). Every widget draws inside the box it is given.
#ifndef HS_GFX_H
#define HS_GFX_H

// Horizontal fader: dark slot, quarter ticks under it, a light cap with a grip line (cyan when focused).
// f 0..1024. Box: x, y, w, 11.
static inline void g_fader(int x, int y, int w, int f, int focus) {
    R(x, y + 3, w, 5, CO_LCD); R(x + 1, y + 5, w - 2, 1, CO_LINE);
    for (int i = 0; i <= 4; i++) R(x + i * (w - 1) / 4, y + 9, 1, 2, i == 4 || i == 0 ? CO_INK3 : CO_EDGE);
    int cx = x + th_clampi(f, 0, 1024) * (w - 7) / 1024;
    R(cx, y, 7, 9, focus ? CO_ACCENT : CO_FADER); R(cx + 3, y + 1, 1, 7, focus ? CO_ON_ACCENT : CO_EDGE);
}
// Pan bar: a slot with a centre detent, the fill running from the centre to the cap. pan -50..50.
static inline void g_pan(int x, int y, int w, int pan, int focus) {
    int m = x + w / 2, cx = x + (th_clampi(pan, -50, 50) + 50) * (w - 7) / 100 + 3;
    R(x, y + 3, w, 5, CO_LCD);
    if (cx < m) R(cx, y + 5, m - cx, 1, focus ? CO_ACCENT : CO_INK2); else R(m, y + 5, cx - m + 1, 1, focus ? CO_ACCENT : CO_INK2);
    R(m, y + 1, 1, 9, CO_INK3);
    R(cx - 3, y + 1, 7, 9, focus ? CO_ACCENT : CO_FADER); R(cx, y + 2, 1, 7, focus ? CO_ON_ACCENT : CO_EDGE);
}
// Envelope: attack rises to the peak, decay falls away (0..127 each); the area under it filled dim.
static inline void g_env(int x, int y, int w, int h, int atk, int dcy, uint32_t c) {
    R(x, y, w, h, CO_LCD); R(x, y + h - 1, w, 1, CO_LINE);
    int iw = w - 4, ih = h - 5, x0 = x + 2, yb = y + h - 2;
    int pk = 2 + atk * (iw * 6 / 10) / 127, end = pk + 3 + dcy * (iw - pk - 3) / 127, py = yb;
    int ly = yb;
    for (int i = 0; i < iw; i++) {
        int yy;
        if (i < pk) yy = yb - ih * i / pk;
        else if (i >= end) yy = yb;
        else { float t = (float)(i - pk) / (end - pk), u = 1 - t; yy = yb - (int)(ih * u * u + .5f); }
        if (yy < y + 1) yy = y + 1;
        for (int j = yy; j <= yb; j++) dot(x0 + i, j, mix(CO_LCD, c, 70), 255);   // the fill
        R(x0 + i, yy, 1, 1, c);
        if (i && ly != yy) { int a = ly < yy ? ly : yy, b = ly < yy ? yy : ly; R(x0 + i, a, 1, b - a + 1, c); }
        ly = yy; (void)py;
    }
}
// Velocity wedge: a triangle growing to the right, filled to vel 0..127.
static inline void g_wedge(int x, int y, int w, int h, int vel, uint32_t c) {
    for (int i = 0; i < w; i++) {
        int hh = 1 + (h - 1) * i / (w - 1);
        for (int j = 0; j < hh; j++) dot(x + i, y + h - 1 - j, i * 127 / w < vel ? c : CO_LINE, 255);
    }
}
// Filter response: type 0 off, 1 LP, 2 HP, 3 BP, 4-6 the same, steeper. cut, res 0..127. The cutoff marked, the resonance a peak.
static inline void g_filt(int x, int y, int w, int h, int type, int cut, int res, uint32_t c) {
    R(x, y, w, h, CO_LCD);
    int iw = w - 4, x0 = x + 2, base = y + h - 5, top = y + 5;
    int fc = cut * (iw - 1) / 127, steep = type >= 4 ? 3 : 2, kind = type == 0 ? 0 : (type - 1) % 3 + 1;
    for (int j = top; j < base; j += 3) R(fc + x0, j, 1, 1, CO_EDGE);   // the cutoff marker
    int ly = -1;
    for (int i = 0; i < iw; i++) {
        int d = i - fc, ad = d < 0 ? -d : d, drop = 0;
        if (kind == 1) drop = d > 0 ? d * steep / 2 : 0;
        else if (kind == 2) drop = d < 0 ? ad * steep / 2 : 0;
        else if (kind == 3) drop = ad * steep / 2;
        int bump = kind && ad < 7 ? res * (h - 12) / 190 * (7 - ad) / 7 : 0;
        int yy = top + (kind ? 2 : 0) + drop - bump; yy = th_clampi(yy, y + 1, base);
        if (kind == 3) yy = th_clampi(yy + 3, y + 1, base);
        for (int j = yy; j <= base; j++) dot(x0 + i, j, mix(CO_LCD, c, 60), 255);
        R(x0 + i, yy, 1, 1, c);
        if (ly >= 0 && ly != yy) { int a = ly < yy ? ly : yy, b = ly < yy ? yy : ly; R(x0 + i, a, 1, b - a + 1, c); }
        ly = yy;
    }
    R(x, y + h - 3, w, 1, CO_LINE);
}
// Pitch ruler: semitone ticks -24..+24, an octave mark every 12, a marker at semi; below it the fine needle (-50..+50 cents).
static inline void g_pitch(int x, int y, int w, int semi, int fine, uint32_t c) {
    R(x, y, w, 16, CO_LCD);
    for (int s = -24; s <= 24; s++) {
        int tx = x + 2 + (s + 24) * (w - 5) / 48, big = s % 12 == 0;
        R(tx, y + (big ? 2 : 5), 1, big ? 8 : 4, big ? CO_INK2 : CO_EDGE);
    }
    int mx = x + 2 + (th_clampi(semi, -24, 24) + 24) * (w - 5) / 48;
    for (int j = 0; j < 3; j++) R(mx - j, y + 11 + j, 2 * j + 1, 1, c);
    R(mx, y + 4, 1, 7, c);
    R(x, y + 18, w, 4, CO_LCD); R(x + w / 2, y + 17, 1, 6, CO_INK3);
    int nx = x + w / 2 + th_clampi(fine, -50, 50) * (w / 2 - 3) / 50; R(nx - 1, y + 18, 3, 4, c);
}
// A toggle switch with its lamp: on = the lever right, the lamp lit. Box 24 x 11.
static inline void g_switch(int x, int y, int on, int focus) {
    R(x, y, 18, 11, CO_LCD); box(x, y, 18, 11, focus ? CO_ACCENT : CO_EDGE);
    R(on ? x + 9 : x + 2, y + 2, 7, 7, on ? CO_FADER : CO_INK3); R(on ? x + 12 : x + 5, y + 3, 1, 5, CO_EDGE);
    R(x + 20, y + 3, 4, 5, on ? CO_PLAY : CO_LINE);
}
// Voices: mono = one dot, poly = a stack of four. Box 22 x 22.
static inline void g_voice(int x, int y, int poly, uint32_t c) {
    R(x, y, 22, 22, CO_LCD);
    if (!poly) { disc(x + 11.f, y + 11.f, 4.f, c); return; }
    disc(x + 6.f, y + 6.f, 2.6f, c); disc(x + 16.f, y + 8.f, 2.6f, c); disc(x + 7.f, y + 16.f, 2.6f, c); disc(x + 15.f, y + 17.f, 2.6f, c);
}
// A group badge: the mute group's number on a rounded cap, or the cut symbol when it is Off.
static inline void g_badge(int x, int y, int w, int h, int grp, uint32_t c) {
    R(x, y, w, h, CO_LCD); box(x, y, w, h, grp ? c : CO_LINE);
    if (!grp) { icx(GX_MGRP, x + (w - 9) / 2, y + (h - 9) / 2, CO_INK3); return; }
    char s[8]; snprintf(s, sizeof s, "%d", grp); C(FM, x, y + (h - 16) / 2 + 1, w, s, CO_INK);
}
// Bar blocks: n repeats as up to 8 blocks (5 px each), the last lit.
static inline void g_blocks(int x, int y, int n, int maxn, uint32_t c) {
    for (int i = 0; i < maxn; i++) R(x + i * 6, y, 5, 8, i < n ? c : CO_LINE);
}
// A level meter bar for a 0..1024 value in a slot: horizontal, with a thin cap.
static inline void g_bar(int x, int y, int w, int h, int f, int bipolar, uint32_t c) {
    R(x, y, w, h, CO_LCD);
    int p = th_clampi(f, 0, 1024) * (w - 2) / 1024;
    if (bipolar) { int m = (w - 2) / 2; R(x + 1 + (p < m ? p : m), y + 1, p < m ? m - p : p - m, h - 2, c); R(x + 1 + m, y, 1, h, CO_INK3); }
    else R(x + 1, y + 1, p, h - 2, c);
}
#endif
