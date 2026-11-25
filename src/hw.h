// Panel + screen helpers shared by hsos (M0 shell) and hsboot (boot menu).
//   panel : "Control Surface" raw MIDI (pads 99/89 on ch 10, buttons 90/80 on ch 1,
//           data encoder CC 100 relative, push = note 111).
//   screen: 320x240 at 32 bpp, drawn into `screen` then copied with fb_flush(). /dev/fb0 (fw 1.3), else DRM (fw 1.4).
#ifndef HS_HW_H
#define HS_HW_H
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <sound/asound.h>
#include "font.h"
#include "display/screen.h"

#define HW_UNUSED __attribute__((unused))

// ---------- panel ----------
static inline long now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }

static inline int open_card(const char *name) {
    FILE *f = fopen("/proc/asound/cards", "r");
    if (!f) { perror("cards"); return -1; }
    char line[256]; int card = -1;
    while (fgets(line, sizeof line, f)) { int n; if (sscanf(line, " %d [", &n) == 1 && strstr(line, name)) { card = n; break; } }
    fclose(f);
    if (card < 0) { fprintf(stderr, "no card '%s'\n", name); return -1; }
    char path[64]; snprintf(path, sizeof path, "/dev/snd/midiC%dD0", card);
    int fd = open(path, O_RDWR | O_NONBLOCK);
    if (fd < 0) { fprintf(stderr, "%s: %s\n", path, strerror(errno)); return -1; }
    struct snd_rawmidi_params prm = {.stream = SNDRV_RAWMIDI_STREAM_INPUT, .buffer_size = 4096,
                                     .avail_min = 1, .mode = SNDRV_RAWMIDI_MODE_FRAMING_NONE};
    if (ioctl(fd, SNDRV_RAWMIDI_IOCTL_PARAMS, &prm) < 0) { perror("rawmidi params"); close(fd); return -1; }
    return fd;
}

static int panel HW_UNUSED = -1;
static inline int panel_send(const unsigned char *b, size_t n) {    // gives up after 250 ms of a full buffer; 0 = all sent, -1 = dropped/partial (caller retries)
    long deadline = now_ms() + 250; size_t left = n; const unsigned char *p = b;
    while (left && now_ms() < deadline) {
        ssize_t w = write(panel, p, left);
        if (w > 0) { p += w; left -= (size_t)w; continue; }
        if (w < 0 && errno != EAGAIN && errno != EINTR) break;
        struct pollfd q = {panel, POLLOUT, 0}; poll(&q, 1, 10);
    }
    if (left && left < n && b[0] == 0xF0) { static const unsigned char f7 = 0xF7; if (write(panel, &f7, 1) < 0) {} }  // never leave a SysEx open
    return left ? -1 : 0;
}
static inline void panel_init(void) {                                // the panel drops input until this
    static const unsigned char init[] = {0xF0, 0x47, 0x7F, 0x5C, 0x42, 0x00, 0x00, 0xF7};
    panel_send(init, sizeof init);
}
static inline void pad_colour(int pad, int r, int g, int b) {        // 0..127 each
    unsigned char m[12] = {0xF0, 0x47, 0x7F, 0x5C, 0x65, 0x00, 0x04, (unsigned char)pad,
                           (unsigned char)r, (unsigned char)g, (unsigned char)b, 0xF7};
    panel_send(m, sizeof m);
}

// Byte-wise MIDI parser for note on/off and CC; returns 1 when msg[0..2] holds a full message.
typedef struct { unsigned char m[3]; int n; } MidiIn;
static inline int midi_feed(MidiIn *p, unsigned char c) {
    if (c >= 0xF8) return 0;                                         // realtime bytes
    if (c & 0x80) { p->m[0] = c; int st = c & 0xF0; p->n = st == 0x80 || st == 0x90 || st == 0xB0 ? 1 : 0; return 0; }
    if (!p->n) return 0;
    p->m[p->n++] = c;
    if (p->n < 3) return 0;
    p->n = 1;                                                        // running status
    return 1;
}

// ---------- screen ----------
static uint32_t *fb HW_UNUSED; static int fbstride HW_UNUSED;
#ifdef HS_SHARED_SCREEN                                              // HS OS ui.c + pg-*.c: one screen, defined in ui.c
extern uint32_t screen[240][320];
#else
static uint32_t screen[240][320] HW_UNUSED;
#endif

static struct screen drm_panel HW_UNUSED;                            // fw 1.4: no /dev/fb0; .ok = the DRM panel is in use

static inline int fb_open(void) {
    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0 && screen_open(&drm_panel) == 0) { fb = drm_panel.px; fbstride = drm_panel.stride; return 0; }
    if (fd < 0) { perror("fb0"); return -1; }
    struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f)) { perror("fb info"); close(fd); return -1; }
    if (v.bits_per_pixel != 32 || v.xres < 320 || v.yres < 240) { fprintf(stderr, "fb0 %ux%u %ubpp\n", v.xres, v.yres, v.bits_per_pixel); close(fd); return -1; }
    if (ioctl(fd, FBIOBLANK, FB_BLANK_UNBLANK)) perror("fb unblank");   // stopping stock powers the panel down
    fbstride = (int)(f.line_length / 4);
    fb = mmap(0, f.line_length * v.yres, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { perror("fb mmap"); fb = NULL; close(fd); return -1; }
    return 0;
}
static inline void fb_flush(void) {
    if (drm_panel.ok && drm_panel.portrait) {                         // 240x320 panel: transpose
        for (int x = 0; x < 320; x++) for (int y = 0; y < 240; y++) fb[(size_t)x * fbstride + y] = screen[y][x];
    } else for (int y = 0; y < 240; y++) memcpy(fb + (size_t)y * fbstride, screen[y], 320 * 4);
    if (drm_panel.ok) {
        const int r[1][4] = {{0, 0, drm_panel.portrait ? 240 : 320, drm_panel.portrait ? 320 : 240}};
        screen_flush(&drm_panel, r, 1);
    }
}
static inline void fill(int x, int y, int w, int h, uint32_t c) {
    for (int j = y < 0 ? 0 : y; j < y + h && j < 240; j++) for (int i = x < 0 ? 0 : x; i < x + w && i < 320; i++) screen[j][i] = c;
}
static inline void text(int x, int y, const char *s, uint32_t c) {  // anti-aliased, 4-bit coverage font
    for (; *s; s++, x += FONT_W) {
        int ch = (unsigned char)*s; if (ch < 32 || ch > 126) ch = '?';
        for (int ry = 0; ry < FONT_H; ry++) for (int cx = 0; cx < FONT_W; cx++) {
            unsigned a = FONT[ch - 32][ry][cx / 2] >> (cx & 1 ? 0 : 4) & 15;
            if (!a || x + cx < 0 || x + cx >= 320 || y + ry < 0 || y + ry >= 240) continue;
            uint32_t bg = screen[y + ry][x + cx], o = 0;
            for (int k = 0; k < 24; k += 8) o |= ((((c >> k) & 255) * a + ((bg >> k) & 255) * (15 - a)) / 15) << k;
            screen[y + ry][x + cx] = o;
        }
    }
}
#endif
