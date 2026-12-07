// hs-menukey.so: SHIFT + STOP held 2 s goes back to the D.S.B Boot menu, for OSes that have no way out of their own
// (HS QOL, HS Tools, MPC Simple, HS FX: stock-based or third-party apps). boot.sh puts it first in LD_PRELOAD.
// It only watches: the panel's bytes pass through untouched. When the app opens the panel's raw MIDI node
// (the card whose /proc/asound/cardN/id is "Surface"), every read() of that fd is scanned for note on/off of
// SHIFT (49) and STOP (81). Both held 2 s -> /tmp/hs-boot/back.sh runs once, in its own session, with a clean
// environment. back.sh stops the app and brings the menu back. No back.sh (no menu on this card) = nothing happens.
// The stock app reads in SNDRV_RAWMIDI_MODE_FRAMING_TSTAMP (32-byte frames, set by the PARAMS ioctl); other apps
// read plain bytes. Both are handled.
// Test overrides: HSMK_DEV = the panel path (no Surface check), HSMK_BACK = the script, HSMK_HOLD_MS = the hold,
// HSMK_FRAMED = read as 32-byte frames from the start (tests/check-menukey.sh).
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define BTN_SHIFT 49
#define BTN_STOP  81
#define BACK      "/tmp/hs-boot/back.sh"

static int panel_fd = -1, framed;
static int shift_down, stop_down, fired;      // touched by the reading thread and the hold timer: __atomic
static unsigned gen;                          // bumped on every SHIFT/STOP change: a timer only fires for its own press
static unsigned char status, d1, nd;          // MIDI parser (running status)

static int is_panel(const char *path) {
    const char *dev = getenv("HSMK_DEV");
    if (dev) return strcmp(path, dev) == 0;
    int card, n = 0;
    if (sscanf(path, "/dev/snd/midiC%dD0%n", &card, &n) != 1 || path[n]) return 0;
    char p[64], id[32] = {0};
    snprintf(p, sizeof p, "/proc/asound/card%d/id", card);
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    int ok = fgets(id, sizeof id, f) && strncmp(id, "Surface", 7) == 0 && (id[7] == '\n' || !id[7]);
    fclose(f);
    return ok;
}

static void go_back(void) {
    if (__atomic_exchange_n(&fired, 1, __ATOMIC_SEQ_CST)) return;   // once per app run
    const char *s = getenv("HSMK_BACK"); if (!s) s = BACK;
    if (access(s, R_OK) != 0) { __atomic_store_n(&fired, 0, __ATOMIC_SEQ_CST); return; }
    char me[16]; snprintf(me, sizeof me, "%d", (int)getpid());     // back.sh closes this process, whatever it is called
    char *argv[] = {"sh", (char *)s, me, NULL};
    char *envp[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", NULL};   // no LD_PRELOAD: back.sh's tools load nothing of ours
    posix_spawnattr_t a; posix_spawnattr_init(&a);
    posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSID);
    pid_t pid;
    if (posix_spawn(&pid, "/bin/sh", NULL, &a, argv, envp) != 0) __atomic_store_n(&fired, 0, __ATOMIC_SEQ_CST);
    posix_spawnattr_destroy(&a);
}

static void *hold(void *arg) {
    unsigned my = (unsigned)(unsigned long)arg;
    const char *h = getenv("HSMK_HOLD_MS");
    long ms = h ? atol(h) : 2000;
    struct timespec t = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
    if (__atomic_load_n(&gen, __ATOMIC_SEQ_CST) == my && __atomic_load_n(&shift_down, __ATOMIC_SEQ_CST) &&
        __atomic_load_n(&stop_down, __ATOMIC_SEQ_CST)) go_back();
    return NULL;
}

static void button(unsigned char note, int down) {
    int *b = note == BTN_SHIFT ? &shift_down : note == BTN_STOP ? &stop_down : NULL;
    if (!b || __atomic_load_n(b, __ATOMIC_SEQ_CST) == down) return;
    __atomic_store_n(b, down, __ATOMIC_SEQ_CST);
    unsigned my = __atomic_add_fetch(&gen, 1, __ATOMIC_SEQ_CST);
    if (shift_down && stop_down) {
        pthread_t t; pthread_attr_t a; pthread_attr_init(&a);
        pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
        pthread_create(&t, &a, hold, (void *)(unsigned long)my);
        pthread_attr_destroy(&a);
    }
}

static void feed(const unsigned char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = b[i];
        if (c >= 0xF8) continue;                          // realtime: no effect on running status
        if (c & 0x80) { status = c >= 0xF0 ? 0 : c; nd = 0; continue; }
        if ((status & 0xE0) != 0x80) continue;            // only note off (8n) / note on (9n)
        if (nd == 0) { d1 = c; nd = 1; continue; }
        nd = 0;
        button(d1, (status & 0xF0) == 0x90 && c > 0);
    }
}

static void scan(const unsigned char *b, ssize_t n) {
    if (n <= 0) return;
    if (!framed) { feed(b, (size_t)n); return; }
    for (ssize_t o = 0; o + 32 <= n; o += 32)             // {type, len, pad[2], tv_nsec, tv_sec, data[16]}
        if (b[o] == 0 && b[o + 1] <= 16) feed(b + o + 16, b[o + 1]);
}

static void opened(int fd, const char *path, int flags) {
    // Stock opens separate input and LED output descriptors for the same ALSA node.
    if (fd >= 0 && (flags & O_ACCMODE) != O_WRONLY && path && is_panel(path)) {
        panel_fd = fd; framed = getenv("HSMK_FRAMED") != NULL; status = nd = 0;   // HSMK_FRAMED: checks only
        __atomic_store_n(&shift_down, 0, __ATOMIC_SEQ_CST); __atomic_store_n(&stop_down, 0, __ATOMIC_SEQ_CST);
    }
}

#define NEXT(name) static __typeof__(name) *real; if (!real) real = (__typeof__(name) *)dlsym(RTLD_NEXT, #name)
#define MODE(flags) mode_t m = 0; if ((flags) & (O_CREAT | O_TMPFILE)) { va_list ap; va_start(ap, flags); m = va_arg(ap, mode_t); va_end(ap); }

int open(const char *p, int f, ...)   { MODE(f); NEXT(open);   int fd = real(p, f, m); opened(fd, p, f); return fd; }
int open64(const char *p, int f, ...) { MODE(f); NEXT(open64); int fd = real(p, f, m); opened(fd, p, f); return fd; }
int openat(int d, const char *p, int f, ...)   { MODE(f); NEXT(openat);   int fd = real(d, p, f, m); opened(fd, p, f); return fd; }
int openat64(int d, const char *p, int f, ...) { MODE(f); NEXT(openat64); int fd = real(d, p, f, m); opened(fd, p, f); return fd; }
int __open_2(const char *p, int f)   { NEXT(__open_2);   int fd = real(p, f); opened(fd, p, f); return fd; }
int __open64_2(const char *p, int f) { NEXT(__open64_2); int fd = real(p, f); opened(fd, p, f); return fd; }

ssize_t read(int fd, void *b, size_t n) { NEXT(read); ssize_t r = real(fd, b, n); if (fd == panel_fd) scan(b, r); return r; }
ssize_t __read_chk(int fd, void *b, size_t n, size_t bl) {
    NEXT(__read_chk); ssize_t r = real(fd, b, n, bl); if (fd == panel_fd) scan(b, r); return r;
}
int close(int fd) { NEXT(close); if (fd == panel_fd) panel_fd = -1; return real(fd); }

// struct snd_rawmidi_params (aarch64): int stream; size_t buffer_size, avail_min; bitfield; unsigned mode; ...
struct rmparams { int stream; size_t buffer_size, avail_min; unsigned no_active_sensing : 1; unsigned mode; unsigned char reserved[12]; };
int ioctl(int fd, unsigned long req, ...) {
    va_list ap; va_start(ap, req); void *arg = va_arg(ap, void *); va_end(ap);
    NEXT(ioctl);
    int r = real(fd, req, arg);
    if (r == 0 && fd == panel_fd && _IOC_TYPE(req) == 'W' && _IOC_NR(req) == 0x10 && arg) {
        const struct rmparams *p = arg;
        if (p->stream == 1) framed = p->mode & 1;         // input stream, SNDRV_RAWMIDI_MODE_FRAMING_TSTAMP
    }
    return r;
}
