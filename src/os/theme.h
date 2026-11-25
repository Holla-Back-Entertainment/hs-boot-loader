// HS-D.S.B theme: the design system as code. Colour tokens, type, spacing and the widget kit every page
// draws with. Pages use these tokens and widgets only: no raw hex, no hand-rolled fonts.
// Look: the HS-QOL card's "Pro Tools / SSL console". Charcoal and slate panels on near-black, a thin
// red rule under the header, cyan for focus and selection, yellow for the value being edited, cream VU
// faces, SSL colour-coded section tabs, green framed titles, black console knobs with a white pointer,
// seven-segment LED counters, monospaced type, and the HS checker as the accent. Every colour is
// sampled from Henry's HS-QOL screens (docs/refs/hs-qol/); see docs/HS-OS-THEME.md for the table.
//
// Draws into hw.h's `screen` (320x240 XRGB). No libm: hsboot links without it. Every drawing call
// feeds the layout checker (th_faults): out of bounds, a label that does not fit, text over text.
#ifndef HS_THEME_H
#define HS_THEME_H
#include <stdint.h>
#include <string.h>
#include "../hw.h"
#include "fonts.h"
#include "icons.h"

#define TH_UNUSED __attribute__((unused))

// ---------- colour tokens (contrast table: python3 tools/contrast.py) ----------
enum {
    CO_BG       = 0x0C1215,   // near-black well: the page
    CO_HEAD     = 0x141B1F,   // header bar, tabs at rest
    CO_SURF     = 0x192227,   // charcoal panel: cells, rows, strips
    CO_RAISE    = 0x242B31,   // the lit / selected panel
    CO_LINE     = 0x30383E,   // hairlines, tracks, empty lamps
    CO_EDGE     = 0x465157,   // panel frames
    CO_SHADE    = 0x3A4046,   // slate: the checker's dark square, used things
    CO_LCD      = 0x080B0D,   // readout wells: values, counters, meters
    CO_SEL      = 0x344252,   // the selected list row (navy)
    CO_INK      = 0xE8EEF6,   // primary text and values
    CO_INK2     = 0xB5BCC2,   // secondary text: labels, names at rest
    CO_INK3     = 0x8696A0,   // tertiary: empty, free, hints (>= 4.5:1 on every surface)
    CO_ACCENT   = 0x4CB8E7,   // cyan: focus, selection, value bars, playhead tip
    CO_ON_ACCENT= 0x0C1215,   // text on a cyan or light fill
    CO_EDIT     = 0xFFCD19,   // yellow: the value the wheel is editing
    CO_RULE     = 0xC8061C,   // the red rule under every header
    CO_PLAY     = 0x3CC058,   // playing, start marker, good
    CO_REC      = 0xFF5F4F,   // recording, end marker, errors
    CO_MUTE     = 0xF55B1E,   // muted, bypassed, warnings
    CO_SOLO     = 0xFFC219,   // solo
    CO_LOOP     = 0xB79BFF,   // loop marker, loop state
    CO_AMBER    = 0xFFB030,   // time signature, integrated loudness
    CO_MET_LO   = 0x32CD5B,   // meter LEDs: up to -6 dB
    CO_MET_MID  = 0xF2B122,   //   -6 dB .. 0 dB
    CO_MET_HI   = 0xF53728,   //   over 0 dB
    CO_PEAK     = 0xFFECB5,   // meter peak hold
    CO_CREAM    = 0xEEE4C4,   // VU face
    CO_CREAM_INK= 0x22201C,   // VU scale, numbers, needle
    CO_VU_RED   = 0xD83A30,   // VU red zone
    CO_SEG_RED  = 0xD31145,   // the beat counter's LEDs
    CO_TITLE_BG = 0x112519,   // the framed green title
    CO_TITLE    = 0xA9ED7B,
    CO_TITLE_ED = 0x4A7942,
    CO_KNOB     = 0x1C1D20,   // console knob body
    CO_KNOB_RIM = 0x3A3D42,   //   its rim
    CO_KNOB_PTR = 0xF4F4F0,   //   its pointer
    CO_FADER    = 0xE0E0D8,   // fader cap
    CO_K1       = 0x3A78D0,   // K1 / K2 / K3 knob caps (blue, green, red)
    CO_K2       = 0x3CC058,
    CO_K3       = 0xD83A30,
    CO_SEC_FILT = 0xE0A353,   // SSL section colours: filters
    CO_SEC_LF   = 0xA58D63,   //   low
    CO_SEC_LM   = 0x69A9D1,   //   low mid
    CO_SEC_HM   = 0x70B982,   //   high mid
    CO_SEC_HF   = 0xD66C61,   //   high
    CO_SEC_COMP = 0xDDBD68,   //   dynamics
    CO_SEC_GATE = 0x7CB6A7,   //   gate
    CO_SEC_DESS = 0xC48FC9,   //   de-esser
};
// ---------- FX faceplate tokens: the HS-QOL card's plates (hs_fx_faceplate.h, hs_fx.c, hs_eq2_view.h), per effect ----------
// Read from the card's drawing code (read only) and checked against docs/refs/hs-qol/hs-*.png. Only pg-fx.c's plates use them.
enum {
    // shared rack parts
    CO_PL_FACE    = 0x101719,   // the default plate face
    CO_PL_FRAME   = 0x465259,   //   its frame
    CO_PL_GEAR    = 0x11171B,   // the gear plates' metal (Saturator, Air Exciter)
    CO_PL_SCREW   = 0x373D3E,   // a fastener
    CO_PL_SCREW_HI= 0xA6A69B,   //   its slot
    CO_PL_WELL    = 0x0A0F12,   // a knob's value well
    CO_PL_WELL_ED = 0x323D43,   //   its frame
    CO_PL_EMPTY   = 0x344147,   // a free knob's dash
    CO_PL_VALUE   = 0xB7E0CE,   // value print on the rack plates
    CO_PL_BAR     = 0x343F45,   // the gear plates' rail
    // the rack knob (Channel Strip, Drive Sat, Bus Comp, Para EQ, Bass Focus, Tube Strip)
    CO_RK_SHADOW  = 0x090E10, CO_RK_RIM = 0x778287, CO_RK_SKIRT = 0x22282C, CO_RK_FACE = 0x151B20,
    CO_RK_TICK    = 0x778187, CO_RK_TICK_C = 0xCED2CD, CO_RK_PTR = 0xF1EFE4, CO_RK_OFF = 0x6E787D,
    // the gear knob (Saturator, Air Exciter): cyan pointer dots
    CO_GK_EDGE    = 0x080D10, CO_GK_RIM_HI = 0x858D8B, CO_GK_RIM_LO = 0x404A4D, CO_GK_SKIRT = 0x151C1F,
    CO_GK_FACE_HI = 0x333D40, CO_GK_FACE_LO = 0x20282C, CO_GK_TICK = 0x616D71, CO_GK_TICK_C = 0xABB5B6, CO_GK_OFF = 0x687579,
    // the green dot-matrix title (gear plates)
    CO_GT_BG      = 0x07160B, CO_GT_EDGE = 0x586450, CO_GT_EDGE_IN = 0x0B100B, CO_GT_FILL = 0x0E2412,
    CO_GT_DOT     = 0x427A33, CO_GT_HI = 0xA6EE75, CO_GT_OFF = 0x1A3519,
    CO_SAT        = 0xC99054,   // HS Saturator accent
    CO_EXC        = 0x71BFB3,   // HS Air Exciter accent
    // HS Pump: black face, blue print, LED ratio column, Det / Sat lamps
    CO_PUMP       = 0x2FA8E8, CO_PUMP_FACE = 0x08090B, CO_PUMP_INK = 0xF0F0EC, CO_PUMP_NUM = 0xD0D0CC,
    CO_PUMP_LAMP  = 0x101317, CO_PUMP_LAMP_ED = 0x2A5F7E, CO_PUMP_LAMP_ON = 0xBFE6FA, CO_PUMP_LAMP_INK = 0xB8D8EA,
    CO_PUMP_KEYDIM= 0x4A6878, CO_PUMP_DARK = 0x050608,
    CO_LED_SOCKET = 0x050506, CO_LED_GREEN = 0x46C84A, CO_LED_YELLOW = 0xE2D23A, CO_LED_ORANGE = 0xF08A2C, CO_LED_RED = 0xE8382C,
    CO_LED_KEY    = 0xF2A23A,   // a key bus lamp (KEY A)
    CO_LED_HI     = 0xFFFFFF,   // a lit LED's glint
    CO_PK_SHADOW  = 0x000000, CO_PK_BODY = 0x2B2D31, CO_PK_INNER = 0x141518, CO_PK_TICK = 0xE8E8E8, CO_PK_OFF = 0x7A7F84,   // the Pump knob
    // HS Heat: black face, yellow-green screen, amber lamps, light grey knobs with a white dot
    CO_HEAT_FACE  = 0x0C0C0D, CO_HEAT_EDGE = 0x3C3C3E, CO_HEAT_TITLE = 0xF2F2EE, CO_HEAT_LCD = 0xD8F040, CO_HEAT_LCD_BG = 0x0B0D02,
    CO_HEAT_LCD_ED= 0x5D6A14, CO_HEAT_RULE = 0x5A5A5C, CO_HEAT_INK = 0xD6D6D2, CO_HEAT_PANEL = 0x111112, CO_HEAT_PANEL_ED = 0x4A4A4C,
    CO_HEAT_ACCENT= 0xE8E6E0, CO_HEAT_LAMP_SOCK = 0x2A1408, CO_HEAT_LAMP_OFF = 0x6A3416, CO_HEAT_LAMP_HI = 0xFFF0B0,
    CO_HK_TICK    = 0xD8D8D4, CO_HK_SHADOW = 0x050505, CO_HK_EDGE = 0x9D9D99, CO_HK_BODY = 0xCFCFCB, CO_HK_TOP = 0xD9D9D5,
    CO_HK_DOT_RIM = 0x2A2A2A, CO_HK_DOT = 0xFFFFFF, CO_HK_OFF_RIM = 0x8A8A86, CO_HK_OFF = 0xB0B0AC,
    // HS Crush: black face, white print, red GR LEDs
    CO_CRUSH_FACE = 0x0A0A0B, CO_CRUSH_EDGE = 0x4A4A4C, CO_CRUSH_INK = 0xEEEEEA, CO_CRUSH_DIM = 0x8A8A86, CO_CRUSH_NOMETER = 0x6A6A68,
    CO_CRUSH_RULE = 0x2A2A2C, CO_CRUSH_ACCENT = 0xD8D8D4,
    // HS Bass Focus: green print, the response it applies
    CO_BF         = 0x48C8A0, CO_BF_FACE = 0x0B0E0F, CO_BF_EDGE = 0x3C4846, CO_BF_INK = 0xEEF2F0, CO_BF_DIM = 0x7E8A88,
    CO_BF_GRAPH   = 0x050707, CO_BF_GRID = 0x141A1A, CO_BF_ZERO = 0x2C3634, CO_BF_FILL = 0x153A30,
    // HS Tube Strip: blue-black face, amber tube print
    CO_TUBE       = 0xF0A040, CO_TUBE_FACE = 0x0D1116, CO_TUBE_EDGE = 0x3A4450, CO_TUBE_INK = 0xF2ECE0, CO_TUBE_DIM = 0x8A8478,
    CO_TUBE_PATH  = 0x2A2014, CO_TUBE_PATH_OFF = 0x15171A, CO_TUBE_PATH_ED = 0x3A3E44, CO_TUBE_HIQ = 0x7FB4E8,
    // HS Channel Strip: SSL section keys (the CO_SEC_* colours) on the default plate
    CO_CH_IO      = 0xA1ADB1, CO_CH_ACCENT = 0x929DA2, CO_CH_INK = 0xD9E0DE, CO_CH_SHIFT = 0xC3B793, CO_CH_KEY_ED = 0x505B62,
    CO_CH_KEY_ON  = 0xDFE6E5, CO_CH_KEY_INK = 0xD7DFE0, CO_CH_DARK = 0x182028,
    // HS Drive Sat: copper
    CO_XS         = 0xD3A164, CO_XS_TITLE = 0xE2DDCA, CO_XS_ON_ED = 0xFFD894, CO_XS_OFF_ED = 0x6B6053, CO_XS_DARK = 0x201B17, CO_XS_INK = 0xE3D9C7,
    // HS Bus Compressor: steel
    CO_PLATE      = 0x8FC3E6, CO_DELAY = 0xE8A25A,                                   // HS Plate steel blue, HS Delay tape amber
    CO_PITCH      = 0xB89AF0, CO_LOFI = 0x9CD86A,                                    // HS Pitch Shift violet, HS Lo-Fi phosphor green
    CO_BUS        = 0x9BAAC0, CO_BUS_KEY = 0x202931, CO_BUS_ON_ED = 0xC4D0DC, CO_BUS_OFF_ED = 0x596672, CO_BUS_TIME = 0x7BA5C1, CO_BUS_MIX = 0xA6BF9E, CO_BUS_COMP = 0xB5BCC2,
    // HS Para EQ: the X-EQ 2 view
    CO_EQ         = 0x77BCB0, CO_EQ_GRID = 0x1F2A2F, CO_EQ_ZERO = 0x3A4950, CO_EQ_LABEL = 0x5E6F76, CO_EQ_CURVE = 0xE6EEE9, CO_EQ_CURVE2 = 0x5F7D8A, CO_EQ_BYP = 0x66767C,
    CO_EQ_TYPE    = 0x9FB0B5, CO_EQ_CHIP = 0x1A2328, CO_EQ_CHIP_G = 0x2B3A40, CO_EQ_SEL = 0xF2F6F4, CO_EQ_DARK = 0x111A17, CO_EQ_NUM = 0x8A9AA0,
    CO_EQ_KEY     = 0x242C33, CO_EQ_KEY_INK = 0xC9D6D6, CO_EQ_BYP_INK = 0xC8A46A,
    CO_EQ_B1 = 0xE0503C, CO_EQ_B2 = 0xD7DC5A, CO_EQ_B3 = 0x45C16F, CO_EQ_B4 = 0x3D8FE3, CO_EQ_B5 = 0xEC923C, CO_EQ_B6 = 0xB56FDC,
};
enum { MSG_NONE, MSG_INFO, MSG_OK, MSG_WARN, MSG_ERROR };   // HsView.msg_kind (ui.h); ERROR draws a modal

// Pad colours: whatever the engine asks for lands on the nearest of these (screen hex + LED 0..127).
static const struct { uint32_t rgb; uint8_t led[3]; } PADPAL[8] TH_UNUSED = {
    {0xF53728, {127, 14, 10}},   // red
    {0xF55B1E, {127, 40, 6}},    // ember
    {0xFFC219, {127, 92, 6}},    // yellow
    {0xA8E05F, {70, 120, 16}},   // lime
    {0x3CC058, {14, 120, 34}},   // green
    {0x4CB8E7, {20, 90, 127}},   // cyan
    {0x6F7BFF, {44, 50, 127}},   // blue
    {0xC48FC9, {100, 40, 104}},  // orchid
};

// ---------- spacing ----------
enum {
    SCR_W = 320, SCR_H = 240,
    GUT = 2,                      // outer gutter
    CUT = 0,                      // corner cut: none, console panels are square
    HEAD_H = 22,                  // header 0..21, red rule + playhead 22..23
    TAB_Y = 25, TAB_H = 20,       // soft-button row
    BODY_Y = 47, BODY_B = 197,    // page content between the tabs and the knob row
    KNOB_Y = 199, KNOB_H = 41,    // K1-K3 cells
    COL_W = 104, COL_X = 106,     // three columns: width and pitch
    ROW_H = 18,                   // list rows
};
#define FS (&FONT_S)              // small: labels, tags (7 px a character)
#define FM (&FONT_M)              // body: names, values (8 px a character)
#define FL (&FONT_L)              // display: big numbers (16 px a character)

// ---------- layout checker ----------
typedef struct { short x, y, w, h; } ThBox;
#ifdef HS_SHARED_SCREEN                                              // ui.c + pg-*.c: one checker, defined in ui.c
extern int th_faults, th_ntb, th_shift;
extern uint32_t th_now, th_flash;   // ui.c: the frame clock (ms), SHIFT held, and when the last knob-ring flash ends
extern ThBox th_tb[256];
#else
static int th_faults TH_UNUSED, th_ntb TH_UNUSED, th_shift TH_UNUSED;
static uint32_t th_now TH_UNUSED, th_flash TH_UNUSED;
static ThBox th_tb[256] TH_UNUSED;   // text drawn this frame
#endif
#ifdef TH_DEBUG                                                      // -DTH_DEBUG: say what failed and where
#define TH_FAULT(why, x, y, w, h) (th_faults++, fprintf(stderr, "layout: %s at %d,%d %dx%d\n", why, x, y, w, h))
#else
#define TH_FAULT(why, x, y, w, h) (th_faults++)
#endif
static inline void th_reset(void) { th_faults = 0; th_ntb = 0; }
// ---- PROGRAMS ---- the header chip: ui_draw fills [0] = "P03" and [1] = the first letters of the name while Programs is on; "" = off, the header is unchanged
#ifdef HS_SHARED_SCREEN
extern char th_hdr_prog[2][12];
#else
static char th_hdr_prog[2][12] TH_UNUSED;
#endif
static inline int th_tbox(int x, int y, int w, int h) {             // 0 = nothing to draw
    if (!w) return 0;
    if (x < 0 || y < 0 || x + w > SCR_W || y + h > SCR_H) TH_FAULT("text off screen", x, y, w, h);
    for (int i = 0; i < th_ntb; i++) if (x < th_tb[i].x + th_tb[i].w && th_tb[i].x < x + w && y < th_tb[i].y + th_tb[i].h && th_tb[i].y < y + h) TH_FAULT("text over text", x, y, w, h);
    if (th_ntb < 256) { th_tb[th_ntb].x = (short)x; th_tb[th_ntb].y = (short)y; th_tb[th_ntb].w = (short)w; th_tb[th_ntb++].h = (short)h; }
    return 1;
}
static inline void th_cover(int x, int y, int w, int h) {           // an overlay hides the text under it
    int k = 0;
    for (int i = 0; i < th_ntb; i++) if (!(x < th_tb[i].x + th_tb[i].w && th_tb[i].x < x + w && y < th_tb[i].y + th_tb[i].h && th_tb[i].y < y + h)) th_tb[k++] = th_tb[i];
    th_ntb = k;
}

// ---------- pixels ----------
static inline int th_clampi(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline uint32_t mix(uint32_t a, uint32_t b, unsigned t) {    // a -> b, t 0..255
    uint32_t rb = ((a & 0xFF00FF) * (255 - t) + (b & 0xFF00FF) * t) >> 8 & 0xFF00FF;
    uint32_t g = ((a & 0xFF00) * (255 - t) + (b & 0xFF00) * t) >> 8 & 0xFF00;
    return rb | g;
}
static inline void dot(int x, int y, uint32_t c, unsigned a) {      // blend one pixel, a 0..255
    if ((unsigned)x >= SCR_W || (unsigned)y >= SCR_H || !a) return;
    screen[y][x] = a >= 255 ? c : mix(screen[y][x], c, a);
}
static inline void R(int x, int y, int w, int h, uint32_t c) {      // solid rect, checked
    if (x < 0 || y < 0 || w < 0 || h < 0 || x + w > SCR_W || y + h > SCR_H) TH_FAULT("rect off screen", x, y, w, h);
    fill(x, y, w, h, c);
}
static inline void shade(int x, int y, int w, int h, uint32_t c, unsigned a) {   // translucent rect (scrims)
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) dot(i, j, c, a);
}
static inline void box(int x, int y, int w, int h, uint32_t c) { R(x, y, w, 1, c); R(x, y + h - 1, w, 1, c); R(x, y, 1, h, c); R(x + w - 1, y, 1, h, c); }
// A surface: a square panel fill (CUT is 0: console panels have no cut corners).
static inline void surf(int x, int y, int w, int h, uint32_t c) {
    if (x < 0 || y < 0 || w < 0 || h < 0 || x + w > SCR_W || y + h > SCR_H) TH_FAULT("surface off screen", x, y, w, h);
    fill(x, y, w, h, c);
}
static inline void surf_edge(int x, int y, int w, int h, uint32_t c) { box(x, y, w, h, c); }   // its 1 px outline (the focus ring)
// A console panel: charcoal fill, 1 px slate frame. cap != 0: a 2 px colour strip along the top, as
// on the HS-QOL strips and section tabs.
static inline void cpanel(int x, int y, int w, int h, uint32_t fillc, uint32_t cap) {
    surf(x, y, w, h, fillc); box(x, y, w, h, CO_EDGE);
    if (cap) R(x + 1, y + 1, w - 2, 2, cap);
}
static inline void lcd(int x, int y, int w, int h) { surf(x, y, w, h, CO_LCD); box(x, y, w, h, CO_LINE); }   // a readout well
static inline void prog_icon(int x, int y, uint32_t c) {            // ---- PROGRAMS ---- the program mark: a 3x3 pad grid in the 9x9 box
    for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) R(x + i * 3, y + j * 3, 2, 2, c);
}
static inline void checker(int x, int y, int w, int h, int sq, uint32_t a, uint32_t b) {   // the HS checker
    for (int j = 0; j < h; j += sq) for (int i = 0; i < w; i += sq)
        fill(x + i, y + j, i + sq > w ? w - i : sq, j + sq > h ? h - j : sq, ((i / sq + j / sq) & 1) ? b : a);
}

// ---------- no-libm maths for the anti-aliased circles and arcs ----------
static inline float th_sqrt(float x) {                              // Newton from a bit-hack guess; good to ~1e-6 here
    if (x <= 0) return 0;
    union { float f; uint32_t i; } u = {x}; u.i = 0x1FBD1DF5 + (u.i >> 1);
    float r = u.f; r = .5f * (r + x / r); r = .5f * (r + x / r); return r;
}
static inline float th_angle(float dx, float dy) {                  // degrees clockwise from 12 o'clock, -180..180
    float ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, a = ax > ay ? ay / ax : ax / (ay > 0 ? ay : 1), s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;   // atan(a), a in 0..1
    if (ax > ay) r = 1.57079637f - r;                                // angle off the vertical
    if (dy > 0) r = 3.14159274f - r;
    if (dx < 0) r = -r;
    return r * 57.2957795f;
}
static inline float th_cov(float v) { return v <= 0 ? 0 : v >= 1 ? 1 : v; }
static inline void disc(float cx, float cy, float r, uint32_t c) {   // anti-aliased filled circle
    for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++) for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
        float d = th_sqrt((x + .5f - cx) * (x + .5f - cx) + (y + .5f - cy) * (y + .5f - cy));
        dot(x, y, c, (unsigned)(255 * th_cov(r + .5f - d)));
    }
}
// Anti-aliased ring from angle a0 to a1 (degrees, a0 < a1, clockwise from 12 o'clock), radius r to its
// outer edge, t thick. a0 == a1 draws nothing.
static inline void arc(float cx, float cy, float r, float t, float a0, float a1, uint32_t c) {
    if (a1 <= a0) return;
    float rm = r - t / 2;
    for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++) for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
        float dx = x + .5f - cx, dy = y + .5f - cy, d = th_sqrt(dx * dx + dy * dy);
        float rad = th_cov(t / 2 + .5f - (d > rm ? d - rm : rm - d));
        if (rad <= 0) continue;
        float a = th_angle(dx, dy), k = d * .0174533f;                // degrees -> pixels at this radius
        float ang = th_cov((a - a0) * k + .5f) * th_cov((a1 - a) * k + .5f);
        dot(x, y, c, (unsigned)(255 * rad * ang));
    }
}
static inline void ring(float cx, float cy, float r, float t, uint32_t c) {   // a full anti-aliased ring, outer radius r
    float rm = r - t / 2;
    for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++) for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
        float dx = x + .5f - cx, dy = y + .5f - cy, d = th_sqrt(dx * dx + dy * dy);
        dot(x, y, c, (unsigned)(255 * th_cov(t / 2 + .5f - (d > rm ? d - rm : rm - d))));
    }
}
// sin (x) and cos (up) of an angle in degrees clockwise from 12 o'clock, -180..180. Taylor series
// on -90..90 (good to ~1e-4), the rest by symmetry.
static inline void th_sincos(float deg, float *s, float *c) {
    float sg = 1;
    if (deg > 90) { deg = 180 - deg; sg = -1; } else if (deg < -90) { deg = -180 - deg; sg = -1; }
    float t = deg * .0174533f, t2 = t * t;
    *s = t * (1 - t2 / 6 * (1 - t2 / 20 * (1 - t2 / 42)));
    *c = sg * (1 - t2 / 2 * (1 - t2 / 12 * (1 - t2 / 30 * (1 - t2 / 56))));
}
static inline void th_ray(float cx, float cy, float r0, float r1, float deg, float w, uint32_t c) {   // a round-capped radial line
    float s, k; th_sincos(deg, &s, &k);
    for (float d = r0; d <= r1 + .01f; d += .75f) disc(cx + s * d, cy - k * d, w, c);
}

// ---------- type ----------
static inline const HsGlyph *th_g(const HsFont *f, int ch) { if (ch < 32 || ch > 126) ch = '?'; return &f->g[ch - 32]; }
static inline int tw(const HsFont *f, const char *s) { int w = 0; for (; *s; s++) w += th_g(f, (unsigned char)*s)->adv; return w; }
static inline void tx(const HsFont *f, int x, int y, const char *s, uint32_t c) {   // y = top of the cell; unchecked
    for (; *s; s++) {
        const HsGlyph *g = th_g(f, (unsigned char)*s); const uint8_t *p = f->px + g->off;
        for (int j = 0; j < g->h; j++) for (int i = 0; i < g->w; i++) dot(x + g->x + i, y + g->y + j, c, p[j * g->w + i]);
        x += g->adv;
    }
}
static inline int T(const HsFont *f, int x, int y, int w, const char *s, uint32_t c) {   // a name from the view: cut to w px
    char b[64]; snprintf(b, sizeof b, "%s", s);
    for (int n = (int)strlen(b); n > 0 && tw(f, b) > w; ) b[--n] = 0;
    int n = tw(f, b);
    if (th_tbox(x, y, n, f->h)) tx(f, x, y, b, c);
    return n;
}
static inline int L(const HsFont *f, int x, int y, int w, const char *s, uint32_t c) {   // a label: must fit w whole
    if (tw(f, s) > w) TH_FAULT(s, x, y, tw(f, s), w);
    return T(f, x, y, w, s, c);
}
static inline void C(const HsFont *f, int x, int y, int w, const char *s, uint32_t c) {  // centred in w
    int n = tw(f, s); L(f, n > w ? x : x + (w - n) / 2, y, w, s, c);
}
static inline void RT(const HsFont *f, int x, int y, int w, const char *s, uint32_t c) { // right-aligned in x..x+w
    int n = tw(f, s); L(f, n > w ? x : x + w - n, y, w, s, c);
}
static inline const HsFont *fit_font(const char *s, int w) { return tw(FM, s) <= w ? FM : FS; }   // FM, or FS when FM does not fit

// ---------- the plate print: HS-QOL's 3x5 pixel face (hs_console.h), for the FX faceplates only ----------
// Upper case (lower case prints as upper), digits, - . / > + : % < ( ) and space. 4 px a character, 5 high.
#define PT_G(a, b, c, d, e) ((a) | (b) << 3 | (c) << 6 | (d) << 9 | (e) << 12)
static inline uint16_t pt_glyph(char c) {
    static const uint16_t AZ[26] = {PT_G(2,5,7,5,5), PT_G(6,5,6,5,6), PT_G(3,4,4,4,3), PT_G(6,5,5,5,6), PT_G(7,4,6,4,7), PT_G(7,4,6,4,4),
        PT_G(3,4,5,5,3), PT_G(5,5,7,5,5), PT_G(7,2,2,2,7), PT_G(1,1,1,5,2), PT_G(5,5,6,5,5), PT_G(4,4,4,4,7), PT_G(5,7,7,5,5),
        PT_G(5,7,7,7,5), PT_G(2,5,5,5,2), PT_G(6,5,6,4,4), PT_G(2,5,5,7,3), PT_G(6,5,6,5,5), PT_G(3,4,2,1,6), PT_G(7,2,2,2,2),
        PT_G(5,5,5,5,7), PT_G(5,5,5,5,2), PT_G(5,5,7,7,5), PT_G(5,5,2,5,5), PT_G(5,5,2,2,2), PT_G(7,1,2,4,7)};
    static const uint16_t D[10] = {PT_G(7,5,5,5,7), PT_G(2,6,2,2,7), PT_G(6,1,7,4,7), PT_G(6,1,3,1,6), PT_G(5,5,7,1,1),
        PT_G(7,4,6,1,6), PT_G(3,4,6,5,2), PT_G(7,1,2,2,2), PT_G(2,5,2,5,2), PT_G(2,5,3,1,6)};
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c >= 'A' && c <= 'Z') return AZ[c - 'A'];
    if (c >= '0' && c <= '9') return D[c - '0'];
    switch (c) {
    case '-': return PT_G(0,0,7,0,0); case '.': return PT_G(0,0,0,0,2); case '/': return PT_G(1,1,2,4,4); case '>': return PT_G(4,2,1,2,4);
    case '<': return PT_G(1,2,4,2,1); case '+': return PT_G(0,2,7,2,0); case ':': return PT_G(0,2,0,2,0); case '%': return PT_G(5,1,2,4,5);
    case '(': return PT_G(1,2,2,2,1); case ')': return PT_G(4,2,2,2,4);
    }
    return 0;
}
static inline int pt_w(const char *s) { int n = (int)strlen(s); return n ? n * 4 - 1 : 0; }
static inline int pt(int x, int y, const char *s, uint32_t c) {     // the plate print at x, y (top); returns its width
    int w = pt_w(s);
    if (!th_tbox(x, y, w, 5)) return 0;
    for (; *s; s++, x += 4) {
        uint16_t g = pt_glyph(*s);
        for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++) if (g >> (j * 3) & (4 >> i)) dot(x + i, y + j, c, 255);
    }
    return w;
}

// ---------- icons: 9x9, '#' = ink ----------
enum { IC_FOLDER, IC_FILE, IC_PLAY, IC_STOP, IC_LOOP, IC_LOCK, IC_MUTE, IC_SOLO, IC_METRO, IC_REV, IC_N };
static const char *const ICONS[IC_N][9] TH_UNUSED = {
    {"####.....", "#####....", "#########", "#########", "#########", "#########", "#########", "#########", "........."},
    {"....#....", "..#.#....", "..#.#.#..", "#.#.#.#.#", "#.#.#.#.#", "..#.#.#..", "..#.#....", "....#....", "........."},
    {"##.......", "####.....", "######...", "########.", "#########", "########.", "######...", "####.....", "##......."},
    {"#########", "#########", "#########", "#########", "#########", "#########", "#########", "#########", "#########"},
    {"..######.", ".#.....##", "#.....###", "#........", "#.......#", "........#", "###.....#", "##.....#.", ".######.."},
    {"..#####..", ".##...##.", ".#.....#.", "#########", "####.####", "###...###", "####.####", "#########", "#########"},
    {"...#.....", "..##.....", "####.#..#", "####..##.", "####..##.", "####.#..#", "..##.....", "...#.....", "........."},
    {"..#####..", ".#.....#.", "#.......#", "#.......#", "##.....##", "###...###", "###...###", "##.....##", "........."},
    {"....#....", "...#.#..#", "...#.#.#.", "..#..##..", "..#..#...", ".#..#..#.", ".#.....#.", "#########", "........."},
    {"...#.....", "..##.....", ".########", "##.......", ".########", "..##.....", "...#.....", ".........", "........."},
};
static inline void icon(int id, int x, int y, uint32_t c) {
    if (x < 0 || y < 0 || x + 9 > SCR_W || y + 9 > SCR_H) TH_FAULT("icon off screen", x, y, 9, 9);
    for (int j = 0; j < 9; j++) for (int i = 0; i < 9; i++) if (ICONS[id][j][i] == '#') dot(x + i, y + j, c, 255);
}
static inline void icx(int id, int x, int y, uint32_t c) {           // a pictogram from icons.h (tools/make_icons.py)
    if (x < 0 || y < 0 || x + 9 > SCR_W || y + 9 > SCR_H) TH_FAULT("icon off screen", x, y, 9, 9);
    for (int j = 0; j < 9; j++) for (int i = 0; i < 9; i++) if (ICX[id][j][i] == '#') dot(x + i, y + j, c, 255);
}
// The pictogram of a soft-key function or a knob name, -1 = none (then the word stands alone).
static inline int fn_glyph(const char *s) {
    static const struct { const char *n; int8_t g; } M[] = {
        {"Trim", GX_TRIM}, {"Mix", GX_SPK}, {"Amp Env", GX_ENV}, {"Flt Env", GX_ENV}, {"Tune", GX_WAVE}, {"Filter", GX_FILT},
        {"Back", GX_BACK}, {"Save", GX_DISK}, {"Save As", GX_DISK}, {"Load", GX_DISK}, {"Insert", GX_PLUS}, {"Ins Above", GX_PLUS},
        {"Remove", GX_MINUS}, {"Export", GX_EXPORT}, {"Cancel", GX_X}, {"Do It!", GX_CHECK}, {"Erase", GX_X}, {"Erase All", GX_X},
        {"Delete", GX_TRASH}, {"Quantize", GX_GRID}, {"Tempo", GX_CLOCK}, {"Volume", GX_SPK}, {"Level", GX_SPK}, {"Cutoff", GX_FILT},
        {"Reso", GX_FILT}, {"Attack", GX_ENV}, {"Decay", GX_ENV}, {"Release", GX_ENV}, {"Pan", GX_PAN}, {"Start", GX_TRIM}, {"End", GX_TRIM},
        {"Semi Tune", GX_WAVE}, {"Fine Tune", GX_WAVE}, {"Mute Grp", GX_MGRP}, {"Send A", GX_EXPORT}, {"Send B", GX_EXPORT}, {"Mix", GX_SPK},
        {"Overview", GX_GRID}, {"Focus", GX_PUSH}, {"SD Card", GX_EXPORT}, {"Send C", GX_EXPORT}, {"Send D", GX_EXPORT}, {"Settings", GX_SUN}, {"Save first", GX_DISK}, {"Discard", GX_TRASH}, {"Rec Q: On", GX_GRID}, {"Rec Q: Off", GX_GRID},
    };
    for (unsigned i = 0; i < sizeof M / sizeof M[0]; i++) if (!strcmp(M[i].n, s)) return M[i].g;
    if (!strcmp(s, "Mute")) return -2;
    if (!strcmp(s, "Solo")) return GX_SOLO;
    if (!strcmp(s, "Play")) return -3;
    return -1;
}
static inline void fn_icon(int g, int x, int y, uint32_t c) { if (g >= 0) icx(g, x, y, c); else if (g == -2) icon(IC_MUTE, x, y, c); else if (g == -3) icon(IC_PLAY, x, y, c); }
static inline void rec_dot(int x, int y, uint32_t c) { disc(x + 4.5f, y + 4.5f, 4.2f, c); }   // the record icon, in the 9x9 box

// An alpha mask (0..255 per pixel, w x h) drawn in one colour, scaled up s times with bilinear
// smoothing: the DRUMS SAMPLE BASS mark (dsb_logo.h). Footprint w*s x h*s at x, y.
static inline void alpha_mask(const unsigned char *a, int w, int h, int x, int y, float s, uint32_t c) {
    int W = (int)(w * s + .5f), H = (int)(h * s + .5f);
    if (x < 0 || y < 0 || x + W > SCR_W || y + H > SCR_H) TH_FAULT("mask off screen", x, y, W, H);
    for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) {
        float fx = (i + .5f) / s - .5f, fy = (j + .5f) / s - .5f;
        int x0 = fx < 0 ? 0 : (int)fx, y0 = fy < 0 ? 0 : (int)fy, x1 = x0 + 1 < w ? x0 + 1 : x0, y1 = y0 + 1 < h ? y0 + 1 : y0;
        float tx_ = fx - x0 < 0 ? 0 : fx - x0, ty = fy - y0 < 0 ? 0 : fy - y0;
        float v = (a[y0 * w + x0] * (1 - tx_) + a[y0 * w + x1] * tx_) * (1 - ty) + (a[y1 * w + x0] * (1 - tx_) + a[y1 * w + x1] * tx_) * ty;
        dot(x + i, y + j, c, (unsigned)(v + .5f));
    }
}

// ---------- seven-segment LEDs (the seq desk's counters) ----------
// Digits, '-', ' ', '.', ':' at height h. Unlit segments glow faintly in `ghost` (0 = none), as on a
// real LED display. Returns the width; the box counts as text for the layout checker.
static inline int seg7_w(int h, const char *s) {
    int dw = h * 5 / 9, t = h / 8 < 2 ? 2 : h / 8, w = 0;
    for (; *s; s++) w += *s == '.' || *s == ':' ? t + 3 : dw + t + 1;
    return w;
}
static inline int seg7(int x, int y, int h, const char *s, uint32_t on, uint32_t ghost) {
    static const uint8_t SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};   // gfedcba
    int dw = h * 5 / 9, t = h / 8 < 2 ? 2 : h / 8, mid = (h - t) / 2, w = seg7_w(h, s);
    th_tbox(x, y, w, h);
    for (; *s; s++) {
        if (*s == '.' || *s == ':') {
            R(x + 1, y + h - t, t, t, on);
            if (*s == ':') R(x + 1, y + h / 3 - t / 2, t, t, on);
            x += t + 3; continue;
        }
        int bits = *s >= '0' && *s <= '9' ? SEG[*s - '0'] : *s == '-' ? 0x40 : 0;
        const short sg[7][4] = {{(short)(x + t), (short)y, (short)(dw - 2 * t), (short)t},                       // a
                                {(short)(x + dw - t), (short)(y + t), (short)t, (short)(mid - t)},                 // b
                                {(short)(x + dw - t), (short)(y + mid + t), (short)t, (short)(h - 2 * t - mid)},   // c
                                {(short)(x + t), (short)(y + h - t), (short)(dw - 2 * t), (short)t},               // d
                                {(short)x, (short)(y + mid + t), (short)t, (short)(h - 2 * t - mid)},              // e
                                {(short)x, (short)(y + t), (short)t, (short)(mid - t)},                            // f
                                {(short)(x + t), (short)(y + mid), (short)(dw - 2 * t), (short)t}};                // g
        for (int i = 0; i < 7; i++) if ((bits >> i & 1) || ghost) R(sg[i][0], sg[i][1], sg[i][2], sg[i][3], bits >> i & 1 ? on : ghost);
        x += dw + t + 1;
    }
    return w;
}

// ---------- widgets ----------
// The HS chip: a 12x12 checker, the brand in the corner of every header.
static inline void hs_chip(int x, int y) { checker(x, y, 12, 12, 3, CO_INK, CO_SHADE); }

// Header: chip, page tag (small caps), a slate divider, context, transport icon, bar.beat, tempo, and
// under it the red rule; the playhead runs along the rule (brighter behind it, a light tip on it).
// transport: 0 stopped, 1 playing, 2 recording; pulse: beat pulse 0..255 (record dot breathes on it).
// pos 0..1024 along the sequence; -1 = the plain rule.
static inline int th_hdr_right(void) {                              // ---- PROGRAMS ---- where the context text must end: 196, less the program chip
    if (!th_hdr_prog[0][0]) return 196;
    return 196 - (12 + tw(FS, th_hdr_prog[0]) + (th_hdr_prog[1][0] ? 4 + tw(FS, th_hdr_prog[1]) : 0)) - 4;
}
static inline void header(const char *tag, const char *ctx, int transport, int pulse, const char *barbeat, const char *tempo, int pos) {
    R(0, 0, SCR_W, HEAD_H, CO_HEAD);
    hs_chip(6, 5);
    int x = 24 + L(FS, 24, 5, 72, tag, CO_INK2) + 5;
    R(x, 5, 1, 12, CO_EDGE);
    x += 5;
    int cr = th_hdr_right();
    if (th_hdr_prog[0][0]) {                                         // ---- PROGRAMS ---- icon, "P03", the name's first letters, right of the context
        int nw = th_hdr_prog[1][0] ? 4 + tw(FS, th_hdr_prog[1]) : 0;
        prog_icon(cr + 4, 6, CO_ACCENT);
        L(FS, cr + 16, 5, tw(FS, th_hdr_prog[0]), th_hdr_prog[0], CO_ACCENT);
        if (nw) L(FS, cr + 20 + tw(FS, th_hdr_prog[0]), 5, tw(FS, th_hdr_prog[1]), th_hdr_prog[1], CO_INK2);
    }
    T(FM, x, 3, cr - x, ctx, CO_INK);
    {   // the transport lamps: stop, play, rec; the one that is on lights in its colour, the others sit dark
        int on_s = transport == 0, on_p = transport == 1, on_r = transport == 2;
        R(196, 8, 18, 8, CO_LCD);
        R(198, 10, 4, 4, on_s ? CO_INK : CO_LINE);
        for (int j = 0; j < 5; j++) R(204, 9 + j, j < 3 ? j + 1 : 5 - j, 1, on_p ? CO_PLAY : CO_LINE);
        disc(210.5f, 12.f, 2.3f, on_r ? mix(CO_REC, CO_INK, (unsigned)(pulse / 3)) : CO_LINE);
    }
    if (barbeat) L(FM, 216, 3, 50, barbeat, CO_INK);
    if (tempo) RT(FM, 266, 3, 50, tempo, CO_INK2);
    R(0, HEAD_H, SCR_W, 2, CO_RULE);
    if (pos >= 0) {
        int w = th_clampi(pos, 0, 1024) * SCR_W / 1024;
        R(0, HEAD_H, w, 2, mix(CO_RULE, CO_INK, transport == 2 ? 70 : 110));
        if (w > 2) R(w - 2, HEAD_H, 2, 2, CO_INK);                 // the playhead's bright tip
    }
}

// The button legend before a tab's word: a framed chip, 14 high. s = "B1", "1", or "" for a dot.
// Returns its width.
static inline int btn_chip(int x, int y, const char *s, uint32_t c) {
    if (!*s) { R(x, y + 5, 4, 4, c); return 4; }                     // the dot: a small square lamp
    int w = tw(FS, s) + 4;
    box(x, y, w, 14, c);
    L(FS, x + 2, y + 1, w - 3, s, c);
    return w;
}

// Soft-button tabs B1-B3, stock-style: a lit tab is a light key with dark type, the rest sit dark.
// lit: bit per tab. dots[i] = pages << 4 | current (0 = none): small dashes after the word.
// Each tab reads [B1] Word: the chip names the button. The word is never cut: when "B1" leaves it too
// little room the chip shortens to the numeral, then to a dot, and then the word drops to the small
// size, on all three tabs alike. A free tab ("-") has no chip.
static inline int tab_end(const int8_t *dots, int i) { int d = dots ? dots[i] : 0; return d ? COL_W - 6 - 7 * (d >> 4) : COL_W - 4; }
static inline void tabs(const char *const l[3], int lit, const int8_t *dots) {
    int f = 0;                                                       // form: chip "B1" / "1" / dot, then the same with FS words
    for (int i = 0; i < 3; i++) if (strcmp(l[i], "-"))
        while (f < 5 && 4 + (f % 3 == 2 ? 4 : tw(FS, f % 3 ? "1" : "B1") + 4) + 4 + tw(f < 3 ? FM : FS, l[i]) > tab_end(dots, i)) f++;
    const HsFont *wf = f < 3 ? FM : FS;
    for (int i = 0; i < 3; i++) {
        int x = GUT + i * COL_X, a = lit >> i & 1, d = dots ? dots[i] : 0, free_ = !strcmp(l[i], "-");
        // a console key: a dark cap with a lit top edge and a shadowed foot; lit = the LED under the cap glows
        surf(x, TAB_Y, COL_W, TAB_H, a ? CO_RAISE : CO_HEAD);
        box(x, TAB_Y, COL_W, TAB_H, a ? CO_ACCENT : CO_LINE);
        if (!free_) { R(x + 1, TAB_Y + 1, COL_W - 2, 1, a ? mix(CO_RAISE, CO_INK, 60) : CO_RAISE); R(x + 1, TAB_Y + TAB_H - 2, COL_W - 2, 1, CO_LCD); }
        if (a) { R(x + 2, TAB_Y + TAB_H - 4, COL_W - 4, 2, CO_ACCENT); R(x + 2, TAB_Y + TAB_H - 5, COL_W - 4, 1, mix(CO_RAISE, CO_ACCENT, 90)); }   // the LED bar
        int tw_ = tab_end(dots, i);                                  // the word ends here (page dashes after it)
        if (free_) R(x + COL_W / 2 - 4, TAB_Y + 8, 8, 2, CO_LINE);
        else {
            char full[3] = {'B', (char)('1' + i), 0};
            int cw = btn_chip(x + 4, TAB_Y + 2, full + f % 3, a ? CO_ACCENT : CO_INK3);   // "B1", "1" or "" (the dot)
            int g = fn_glyph(l[i]), wx_ = x + 4 + cw + 4;
            if (g != -1 && wx_ - x + 11 + tw(wf, l[i]) <= tw_) { fn_icon(g, wx_, TAB_Y + 5, a ? CO_ACCENT : CO_INK2); wx_ += 11; }   // the function's pictogram, when the word still fits
            L(wf, wx_, TAB_Y + (wf == FM ? 1 : 3), x + tw_ - wx_, l[i], a ? CO_INK : CO_INK2);
        }
        for (int j = 0; j < d >> 4; j++) {                           // page dashes
            int on = j == (d & 15);
            R(x + tw_ + 2 + j * 7, TAB_Y + 8, 5, 2, on ? (a ? CO_ACCENT : CO_INK) : CO_EDGE);
        }
    }
}

// A console knob: black body, slate rim, white pointer, tick marks (11, every 27 degrees; the centre
// one brighter on a bipolar knob). cap != 0 colours a dot in the middle (K1 blue, K2 green, K3 red).
// f 0..1024 along a 270-degree sweep. Below r 9: body and pointer only. Footprint r + 4 round x, y.
static inline void con_knob(int x, int y, int r, int f, int bipolar, uint32_t cap) {
    float cx = x + .5f, cy = y + .5f, a = -135 + 270.f * th_clampi(f, 0, 1024) / 1024, s, c;
    if (r >= 9) for (int i = 0; i <= 10; i++) {
        th_sincos(-135 + 27.f * i, &s, &c);
        disc(cx + s * (r + 2.5f), cy - c * (r + 2.5f), .7f, i == 5 && bipolar ? CO_INK : CO_INK3);
    }
    disc(cx, cy, (float)r, CO_KNOB_RIM);
    disc(cx, cy, r - 1.6f, CO_KNOB);
    if (cap) disc(cx, cy, r * .32f, cap);
    th_ray(cx, cy, cap ? r * .42f : r * .2f, r - 2.2f, a, r >= 9 ? .85f : .6f, CO_KNOB_PTR);
}
static inline void dial(int cx, int cy, int r, int f, int bipolar, int focus) { (void)focus; con_knob(cx, cy, r, f, bipolar, 0); }

// A K1-K3 cell: a charcoal channel module with the K colour as its 2 px cap, a real console knob (black
// body, white pointer, tick ring) with its K colour dot, and an LCD well: name (INK2), value (INK) and a
// value bar. name NULL = the knob is free here. f 0..1024, bipolar: the bar grows from the centre.
// focus 1 = the wheel owns it: cyan frame and name. focus 2 = it is being edited: the value goes yellow.
static inline void knob_cell(int k, const char *name, const char *val, int f, int bipolar, int focus) {
    static const uint32_t KC[3] = {CO_K1, CO_K2, CO_K3};
    static int lf[3] = {-1, -1, -1}; static uint32_t until[3]; static char ln[3][20];
    int x = GUT + k * COL_X, y = KNOB_Y, h = KNOB_H - 1, wx = x + 31, ww = COL_W - 33, kc = k % 3;
    int flash = 0;                                                   // the ring flashes ~160 ms after the value moves (same knob, same name)
    if (name && !strncmp(ln[kc], name, 19) && lf[kc] >= 0 && lf[kc] != f) { until[kc] = th_now + 160; if (until[kc] > th_flash) th_flash = until[kc]; }
    if (name) { snprintf(ln[kc], sizeof ln[kc], "%s", name); lf[kc] = f; } else { ln[kc][0] = 0; lf[kc] = -1; }
    flash = until[kc] > th_now;
    cpanel(x, y, COL_W, h, CO_SURF, KC[kc]);
    if (focus) box(x, y, COL_W, h, CO_ACCENT);
    if (!name) { con_knob(x + 16, y + 22, 10, 512, 0, 0); lcd(wx, y + 5, ww, h - 8); R(wx + ww / 2 - 4, y + 21, 8, 2, CO_LINE); return; }
    con_knob(x + 16, y + 22, 10, f, bipolar, KC[kc]);
    if (flash) ring(x + 16.5f, y + 22.5f, 13.5f, 1.4f, CO_ACCENT);
    lcd(wx, y + 5, ww, h - 8);
    int g = fn_glyph(name), nw = ww - 6;
    if (g != -1 && tw(FS, name) + 11 <= nw) { fn_icon(g, wx + ww - 12, y + 7, focus ? CO_ACCENT : CO_INK2); nw -= 11; }   // what the knob controls, drawn
    T(FS, wx + 3, y + 6, nw, name, focus ? CO_ACCENT : CO_INK2);
    T(fit_font(val, ww - 6), wx + 3, y + (tw(FM, val) <= ww - 6 ? 18 : 20), ww - 6, val, focus > 1 ? CO_EDIT : CO_INK);
    int bw = ww - 6, p = th_clampi(f, 0, 1024) * bw / 1024, bx = wx + 3, by = y + h - 6;
    R(bx, by, bw, 2, CO_LINE);
    if (bipolar) { int m = bw / 2; R(p < m ? bx + p : bx + m, by, p < m ? m - p : p - m + 1, 2, focus ? CO_ACCENT : CO_INK2); }
    else R(bx, by, p, 2, focus ? CO_ACCENT : CO_INK2);
}

// A list row: focus = a hardware selection, not a bar: a raised cap (RAISE) with a 1 px cyan frame, a 3 px cyan
// lamp on the left and a shadowed foot. Values on it stay at full ink. At rest nothing is drawn.
static inline void row(int x, int y, int w, int h, int focus) {
    if (!focus) return;
    surf(x, y, w, h, CO_RAISE); box(x, y, w, h, CO_ACCENT);
    R(x + 1, y + 1, 3, h - 2, CO_ACCENT);
    R(x + 4, y + 1, w - 5, 1, mix(CO_RAISE, CO_INK, 40)); R(x + 4, y + h - 2, w - 5, 1, CO_LCD);
}
// A value well: the LCD readout a parameter value sits in. Returns nothing; text goes in at x + 3.
static inline void vwell(int x, int y, int w, int h) { lcd(x, y, w, h); }
// A section key label: a small colour-coded cap (the HS-QOL section colour) with its name in INK.
static inline void sec_label(int x, int y, int w, int h, const char *s, uint32_t c) {
    surf(x, y, w, h, CO_HEAD); R(x, y, 3, h, c);
    T(FM, x + 7, y + (h - 16) / 2 + 1, w - 9, s, CO_INK);
}
// A pad: a backlit rubber cap. col 0 = no pad colour. lit = the pad is hit / on: the colour fills it, with a
// glow ring a step darker; otherwise a pad with a colour glows dim (its LED at rest). sel = this pad is the
// current one: a 1 px cyan frame and a cyan corner lamp (never a fill). Returns the ink for text on it.
static inline uint32_t pad_cap(int x, int y, int w, int h, uint32_t col, int lit, int sel) {
    uint32_t base = lit ? mix(CO_BG, col, 120) : col ? mix(CO_SURF, col, 34) : CO_SURF;
    surf(x, y, w, h, CO_LCD);                                        // the well around the cap
    if (lit) { surf(x + 1, y + 1, w - 2, h - 2, base); surf(x + 3, y + 3, w - 6, h - 6, col); }   // glow, then the lit rubber
    else { surf(x + 1, y + 1, w - 2, h - 2, base); R(x + 1, y + 1, w - 2, 1, mix(base, CO_INK, 46)); R(x + 1, y + 1, 1, h - 2, mix(base, CO_INK, 30)); R(x + 1, y + h - 2, w - 2, 1, CO_LCD); }
    if (!lit && col) R(x + 3, y + h - 4, w - 6, 2, mix(CO_SURF, col, 150));   // the LED sliver along the foot
    if (sel) { box(x, y, w, h, CO_ACCENT); R(x + 2, y + 2, 3, 3, CO_ACCENT); }
    else box(x, y, w, h, lit ? mix(CO_LCD, col, 90) : CO_LINE);
    return lit ? CO_ON_ACCENT : CO_INK;
}
// A tag: small caps text in a chip; on = coloured text on a raised chip with a hairline, off = tertiary.
static inline int tag(int x, int y, const char *s, int on, uint32_t c) {
    int w = tw(FS, s) + 8;
    if (on) { surf(x, y, w, 14, CO_HEAD); box(x, y, w, 14, CO_EDGE); }
    L(FS, x + 4, y + 1, w - 8, s, on ? c : CO_INK3);
    return w;
}
// A state tag with a pictogram: the icon lamp lights (colour c) when on, sits dark when off. Returns the width.
static inline int tag_i(int x, int y, const char *s, int ic, int on, uint32_t c) {
    int w = tw(FS, s) + 8 + 11;
    surf(x, y, w, 14, on ? CO_HEAD : CO_BG); box(x, y, w, 14, on ? CO_EDGE : CO_LINE);
    if (on) R(x + 1, y + 12, w - 2, 1, c);                           // the lamp under the cap
    if (ic >= 0) icx(ic, x + 3, y + 2, on ? c : CO_INK3); else icon(-ic - 1, x + 3, y + 2, on ? c : CO_INK3);   // ic < 0: an IC_* icon, as -(IC_x + 1)
    L(FS, x + 14, y + 1, w - 15, s, on ? c : CO_INK3);
    return w;
}
// A key-hint: draws the control itself (a key cap, the data wheel turning or pushed, a pad square, a K knob cap)
// and the short word or sentence beside it. key = "B1".."B3", "SHIFT" (cap lit while SHIFT is held), "PUSH",
// "TURN", "PAD n" / "PADS", "K1".."K3", or any other word (a plain cap). maxx = the right limit of the text.
static inline void th_hint(int x, int y, const char *key, const char *what, int maxx) {
    int w = 0;
    if (!key[0]) { T(FM, x, y, maxx - x, what, CO_INK2); return; }
    static const uint32_t KC[3] = {CO_K1, CO_K2, CO_K3};
    if (!strcmp(key, "PUSH") || !strcmp(key, "TURN")) {
        icx(key[0] == 'P' ? GX_PUSH : GX_TURN, x, y + 3, CO_ACCENT);   // the wheel pushed / turned: the picture is the key
        w = 14;
    } else if (!strcmp(key, "PADS") || !strncmp(key, "PAD ", 4)) {
        if (key[3] == ' ') { R(x, y + 1, 18, 13, CO_LCD); box(x, y + 1, 18, 13, CO_EDGE); R(x + 1, y + 2, 16, 1, CO_LINE); C(FS, x + 1, y + 2, 16, key + 4, CO_INK); w = 22; }
        else { icx(GX_PADS, x, y + 3, CO_ACCENT); w = 14; }
    } else {
        int kn = key[0] == 'K' && key[1] >= '1' && key[1] <= '3' && !key[2], sh = !strcmp(key, "SHIFT"), cw = tw(FS, key) + 8;
        uint32_t fillc = kn ? KC[key[1] - '1'] : sh && th_shift ? CO_ACCENT : CO_RAISE;
        R(x, y + 1, cw, 13, CO_LCD); R(x, y + 1, cw, 12, fillc); box(x, y + 1, cw, 13, sh && th_shift ? CO_INK : CO_EDGE);
        if (!kn) { R(x + 1, y + 2, cw - 2, 1, mix(fillc, CO_INK, 60)); }
        C(FS, x, y + 2, cw, key, kn || (sh && th_shift) ? CO_ON_ACCENT : CO_INK);
        w = cw + 5;
    }
    T(FM, x + w, y, maxx - x - w, what, CO_INK2);
}
// Progress bar, pct 0..100.
static inline void progress(int x, int y, int w, int h, int pct) {
    R(x, y, w, h, CO_LINE);
    R(x, y, th_clampi(pct, 0, 100) * w / 100, h, CO_ACCENT);
}
// LED meter 0..127 on the fader scale (0 = -60 dB, 104 = -6 dB, 115 = 0 dB), peak = the hold line.
// A black well, segments 2 px on 1 off; unlit segments glow faintly in their own colour.
static inline void meter(int x, int y, int w, int h, int val, int peak) {
    int n = th_clampi(val, 0, 127) * h / 127, pk = th_clampi(peak, 0, 127) * h / 127, y6 = 104 * h / 127, y0 = 115 * h / 127;
    R(x, y, w, h, CO_LCD);
    for (int j = 0; j < h; j += 3) {
        int up = h - j;                                              // this segment's height from the bottom
        uint32_t c = up > y0 ? CO_MET_HI : up > y6 ? CO_MET_MID : CO_MET_LO;
        R(x, y + j, w, j + 2 > h ? h - j : 2, up <= n ? c : mix(CO_LCD, c, 46));
    }
    if (pk > 0) R(x, y + h - pk, w, 1, pk > y0 ? CO_MET_HI : CO_PEAK);
}

// A big console knob (FX faceplates, step-edit lanes, the mixer's pan): x, y = centre, r = the body's
// radius, pos 0..1024. label (FS) sits above, value (FM) below, both centred on x in a box 2r + 24 wide
// and must fit; NULL = none. Footprint: x - r - 12 .. x + r + 12, y - r - 18 .. y + 3r/4 + 19.
enum { DB_BIPOLAR = 1, DB_DIM = 2, DB_FOCUS = 4 };   // centre tick lit; label dim; label cyan
static inline void dial_big_ex(int x, int y, int r, int pos, const char *label, const char *value, int fl) {
    int bw = 2 * r + 24;
    con_knob(x, y, r, pos, fl & DB_BIPOLAR, 0);
    if (r < 9 && !(fl & DB_DIM)) ring(x + .5f, y + .5f, r + 1.5f, 1, CO_ACCENT);   // a small knob in focus: a cyan ring
    if (label) C(FS, x - bw / 2, y - r - 18, bw, label, fl & DB_FOCUS ? CO_ACCENT : fl & DB_DIM ? CO_INK3 : CO_INK2);
    if (value) C(FM, x - bw / 2, y + 3 * r / 4 + 4, bw, value, fl & DB_FOCUS ? CO_EDIT : CO_INK);
}
static inline void dial_big(int x, int y, int r, int pos, const char *label, const char *value) { dial_big_ex(x, y, r, pos, label, value, 0); }

// The FX faceplate cell (HS-QOL's HS Pump / Channel Strip): a panel with a cap strip, a screw lamp in
// the corner, the name, a big console knob and the value in a readout well. Focus = cyan frame + cap,
// the lamp lit and the value yellow. name NULL = a free knob: the empty well only.
static inline void knob_face(int x, int y, int w, int h, const char *name, const char *val, int f, int bip, int focus, uint32_t cap) {
    int cx = x + w / 2, r = (h - 52) / 2 > 22 ? 22 : (h - 52) / 2, ky = y + 18 + r + 4;
    cpanel(x, y, w, h, CO_SURF, focus ? CO_ACCENT : cap ? cap : CO_LINE);
    if (focus) box(x, y, w, h, CO_ACCENT);
    R(x + 4, y + 5, 2, 2, focus ? CO_ACCENT : CO_INK3);             // the screw lamp
    lcd(x + 7, y + h - 22, w - 14, 18);
    if (!name) { R(cx - 4, y + h - 14, 8, 2, CO_LINE); return; }
    int n = tw(FS, name); T(FS, x + 10 + (n < w - 20 ? (w - 20 - n) / 2 : 0), y + 5, w - 20, name, focus ? CO_ACCENT : CO_INK2);
    con_knob(cx, ky, r, f, bip, 0);
    const HsFont *vf = fit_font(val, w - 18); n = tw(vf, val);
    T(vf, x + 9 + (n < w - 18 ? (w - 18 - n) / 2 : 0), y + h - 21 + (vf == FM ? 0 : 2), w - 18, val, focus ? CO_EDIT : CO_INK);
}

// A fader: dark slot with a hairline, dB ticks (+6 0 -6 -12 -24 -48, 0 dB longer and brighter) and an
// 11x5 light cap with a grip line, cyan when focused. level in tenths of a dB, -600 (off) .. +60, on the
// meters' fader scale (0 = -60 dB, 127 = +6 dB, linear in dB) so a meter() of the same y and h beside
// it lines up with the ticks. Footprint: x .. x + 14 wide (cap x..x+10, ticks x+12..x+14), y .. y + h.
static inline int fader_y(int y, int h, int pos127) { return y + h - th_clampi(pos127, 0, 127) * h / 127; }   // as meter() fills
static inline int fader_strip(int x, int y, int h, int level, int focus) {
    static const int8_t TK[6] = {6, 0, -6, -12, -24, -48};
    R(x + 3, y, 4, h, CO_LCD); R(x + 5, y + 1, 1, h - 2, CO_LINE);
    for (int i = 0; i < 6; i++) R(x + 12, th_clampi(fader_y(y, h, (TK[i] + 60) * 127 / 66), y, y + h - 1), TK[i] ? 2 : 3, 1, TK[i] ? CO_EDGE : CO_INK3);
    int cy = th_clampi(fader_y(y, h, (th_clampi(level, -600, 60) + 600) * 127 / 660), y + 2, y + h - 3);
    R(x, cy - 2, 11, 5, focus ? CO_ACCENT : CO_FADER);
    R(x + 1, cy, 9, 1, focus ? CO_ON_ACCENT : CO_EDGE);             // the cap's grip line
    return 15;
}

// A list row (menus): a 9x9 icon (IC_*, -1 = none), the name in FM and a > chevron on the right.
// Focus = the navy row with a cyan edge; at rest a hairline under the row. h >= 15.
static inline void chev_row(int x, int y, int w, int h, int ic, const char *name, int focus) {
    if (focus) row(x, y, w, h, 1); else R(x, y + h - 1, w, 1, CO_LINE);
    int tx0 = x + 8;
    if (ic >= 0) { icon(ic, x + 8, y + (h - 9) / 2, focus ? CO_ACCENT : CO_INK2); tx0 = x + 24; }
    T(FM, tx0, y + (h - 16) / 2, x + w - 16 - tx0, name, CO_INK);
    int cx = x + w - 10, cy = y + h / 2;                             // the chevron: a small solid wedge, as on the HS-QOL lists
    for (int j = 0; j < 4; j++) R(cx + j, cy - 3 + j, 1, 7 - 2 * j, focus ? CO_INK : CO_INK3);
}

// A checker divider across the page, between the gutters: 6 px tall, 3 px squares.
static inline void checker_rule(int y) { checker(GUT, y, SCR_W - 2 * GUT, 6, 3, CO_SHADE, CO_BG); }

// The framed green title (HS-QOL's "HS Para EQ BAND 01"): returns its width. h 18 for FM.
static inline int title_box(int x, int y, int w, const char *s) {
    char b[48]; snprintf(b, sizeof b, "%s", s);
    for (int n = (int)strlen(b); n > 0 && tw(FM, b) > w - 8; ) b[--n] = 0;
    int bw = tw(FM, b) + 8;
    surf(x, y, bw, 18, CO_TITLE_BG); box(x, y, bw, 18, CO_TITLE_ED);
    T(FM, x + 4, y + 1, bw - 8, b, CO_TITLE);
    return bw;
}

// SSL section colour of an FX page tab ("FILT", "LF", "COMP", ...): 0 = none (I/O, timing, routing).
static inline uint32_t sec_colour(const char *t) {
    static const struct { const char *t; uint32_t c; } S[] = {
        {"FILT", CO_SEC_FILT}, {"FILTER", CO_SEC_FILT}, {"FLT", CO_SEC_FILT}, {"LF", CO_SEC_LF}, {"BASS", CO_SEC_LF},
        {"LM", CO_SEC_LM}, {"HM", CO_SEC_HM}, {"HF", CO_SEC_HF}, {"TREB", CO_SEC_HF}, {"AIR", CO_SEC_HF},
        {"COMP", CO_SEC_COMP}, {"OPTO", CO_SEC_COMP}, {"GATE", CO_SEC_GATE}, {"DESS", CO_SEC_DESS}, {"DS", CO_SEC_DESS},
    };
    for (unsigned i = 0; i < sizeof S / sizeof S[0]; i++) if (!strcmp(t, S[i].t)) return S[i].c;
    return 0;
}
// A section tab: raised key with its section's 2 px colour strip on top. on = the key lit: light fill
// (or its section colour) with dark type. Returns the width.
static inline int sec_tab(int x, int y, int w, int h, const char *s, int on) {
    uint32_t c = sec_colour(s);
    surf(x, y, w, h, on ? (c ? c : CO_INK2) : CO_RAISE); box(x, y, w, h, on ? CO_INK : CO_EDGE);
    if (c && !on) R(x + 1, y + 1, w - 2, 2, c);
    C(FS, x + 1, y + (h - 12) / 2 + 1, w - 2, s, on ? CO_ON_ACCENT : CO_INK);
    return w;
}

// The cream VU face (the seq desk's): -20 .. +3 VU scale, red over 0, a needle from a pivot below the
// face. val 0..127 on the meters' fader scale (0 = -60 dB, 115 = 0 dB); lbl in the corner ("L", "MST").
// Needs w >= 100, h >= 56.
static inline float vu_angle(float db) {                             // VU ballistics are linear in voltage
    float p = db <= -20 ? .1f : db >= 3 ? 1.4125f : 1;
    if (db > -20 && db < 3) { float e = db / 20 * 2.3025851f, t = 1, s = 1; for (int i = 1; i < 12; i++) { t *= e / i; s += t; } p = s; }   // 10^(db/20)
    return -46 + 92 * (p - .1f) / 1.3125f;
}
static inline void vu(int x, int y, int w, int h, int val, const char *lbl) {
    static const int8_t TK[] = {-20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3};
    static const struct { int8_t db; const char *s; } NUM[] = {{-20, "20"}, {-7, "7"}, {-3, "3"}, {0, "0"}, {3, "+3"}};
    surf(x, y, w, h, CO_SHADE);
    int fx = x + 3, fy = y + 3, fw = w - 6, fh = h - 10;
    surf(fx, fy, fw, fh, CO_CREAM); R(fx, fy + fh, fw, 4, CO_CREAM_INK);   // the face and its shadowed sill
    float cx = fx + fw / 2.f, R_ = fw * .52f, cy = fy + 22 + R_, s, c;   // the scale's top 22 px into the face
    for (int i = 0; i < 11; i++) {                                   // the scale: ticks, then the arc
        float a = vu_angle(TK[i]); th_sincos(a, &s, &c);
        uint32_t col = TK[i] > 0 ? CO_VU_RED : CO_CREAM_INK;
        for (float d = R_; d <= R_ + 4; d += .5f) dot((int)(cx + s * d), (int)(cy - c * d), col, 255);
    }
    arc(cx, cy, R_ + .5f, 1, vu_angle(-20), vu_angle(0), CO_CREAM_INK);
    arc(cx, cy, R_ + 2, 3, vu_angle(0), vu_angle(3), CO_VU_RED);
    for (unsigned i = 0; i < sizeof NUM / sizeof NUM[0]; i++) {
        float a = vu_angle(NUM[i].db); th_sincos(a, &s, &c);
        int n = tw(FS, NUM[i].s), lx = (int)(cx + s * (R_ + 8)) - n / 2, ly = (int)(cy - c * (R_ + 8)) - 8;
        L(FS, lx, ly, n, NUM[i].s, NUM[i].db > 0 ? CO_VU_RED : CO_CREAM_INK);
    }
    C(FM, fx, fy + fh - 30, fw, "VU", CO_CREAM_INK);
    if (lbl) C(FS, fx, fy + fh - 13, fw, lbl, CO_CREAM_INK);
    float db = th_clampi(val, 0, 127) * 66.f / 127 - 60, a = vu_angle(db);
    th_sincos(a, &s, &c);
    float r0 = (cy - (fy + fh - 1)) / (c > .2f ? c : .2f);         // the needle starts where it enters the face
    for (float d = r0; d <= R_ + 3; d += .5f) { float px = cx + s * d, py = cy - c * d; if (py >= fy && py < fy + fh) disc(px, py, .55f, CO_CREAM_INK); }
}

// Messages over the page. A toast replaces the knob row; an error is a modal card over a scrim.
static inline uint32_t msg_colour(int kind) { return kind == MSG_OK ? CO_PLAY : kind == MSG_WARN ? CO_MUTE : kind == MSG_ERROR ? CO_REC : CO_ACCENT; }
static inline void toast(int kind, const char *msg) {
    uint32_t c = msg_colour(kind);
    th_cover(0, KNOB_Y, SCR_W, KNOB_H);
    R(0, KNOB_Y - 2, SCR_W, KNOB_H + 2, CO_BG);
    cpanel(GUT, KNOB_Y, SCR_W - 2 * GUT, KNOB_H - 1, CO_LCD, c);
    if (kind == MSG_WARN) icon(IC_MUTE, 12, KNOB_Y + 15, c); else disc(16.5f, KNOB_Y + 19.5f, 4, c);
    T(FM, 28, KNOB_Y + 12, SCR_W - 36, msg, CO_INK);
}
static inline void modal(const char *title, const char *msg, int kind) {
    uint32_t c = msg_colour(kind);
    char a[64], *b;
    th_cover(0, HEAD_H, SCR_W, SCR_H - HEAD_H);
    shade(0, HEAD_H + 2, SCR_W, SCR_H - HEAD_H - 2, CO_BG, 215);
    int x = 36, y = 84, w = SCR_W - 72, h = 92;
    surf(x, y, w, h, CO_LCD); box(x, y, w, h, CO_INK2);
    R(x + 1, y + 1, w - 2, 2, c);
    L(FS, x + 12, y + 12, w - 24, title, c);
    snprintf(a, sizeof a, "%s", msg);                               // two lines, broken at the last space that fits
    b = NULL;
    if (tw(FM, a) > w - 24) for (int i = (int)strlen(a) - 1; i > 0; i--) if (a[i] == ' ') { a[i] = 0; if (tw(FM, a) <= w - 24) { b = a + i + 1; break; } a[i] = ' '; }
    T(FM, x + 12, y + 32, w - 24, a, CO_INK);
    if (b) T(FM, x + 12, y + 52, w - 24, b, CO_INK);
}
#include "gfx.h"
#endif
