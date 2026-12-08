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
// HSMK_POWER (set only for the menu's Stock pick): stock's own power-key question is reworded to "Go back to the boot
// menu?" and its Yes runs back.sh instead of poweroff. Only a poweroff within 2 min of a power-key press is taken over,
// so a flat battery or an idle shutdown still powers the unit off. From the menu the power key then powers off.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <link.h>
#include <linux/input.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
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

static int go_back(void) {                    // 1 = back.sh is running
    if (__atomic_exchange_n(&fired, 1, __ATOMIC_SEQ_CST)) return 1; // once per app run
    const char *s = getenv("HSMK_BACK"); if (!s) s = BACK;
    if (access(s, R_OK) != 0) { __atomic_store_n(&fired, 0, __ATOMIC_SEQ_CST); return 0; }
    char me[16]; snprintf(me, sizeof me, "%d", (int)getpid());     // back.sh closes this process, whatever it is called
    char *argv[] = {"sh", (char *)s, me, NULL};
    char *envp[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", NULL};   // no LD_PRELOAD: back.sh's tools load nothing of ours
    posix_spawnattr_t a; posix_spawnattr_init(&a);
    posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSID);
    pid_t pid;
    int ok = posix_spawn(&pid, "/bin/sh", NULL, &a, argv, envp) == 0;
    if (!ok) __atomic_store_n(&fired, 0, __ATOMIC_SEQ_CST);
    posix_spawnattr_destroy(&a);
    return ok;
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

// --- the power key in stock (HSMK_POWER) ------------------------------------------------------------------------
static const char *pwr_stamp(void) { const char *p = getenv("HSMK_PWR"); return p ? p : "/run/hs-boot/pwr"; }

static int take_over(const char *path) {      // this exec is the poweroff after the user's Yes: back.sh instead
    if (!path || !getenv("HSMK_POWER")) return 0;
    const char *b = strrchr(path, '/'); b = b ? b + 1 : path;
    struct stat st;
    if (strcmp(b, "poweroff") || stat(pwr_stamp(), &st) || time(NULL) - st.st_mtime > 120) return 0;
    unlink(pwr_stamp());
    return go_back();
}
static void park(void) { signal(SIGTERM, SIG_DFL); for (;;) pause(); }   // back.sh stops the service, us with it

int execve(const char *p, char *const a[], char *const e[]) { NEXT(execve); if (take_over(p)) park(); return real(p, a, e); }
int execv(const char *p, char *const a[])  { NEXT(execv);  if (take_over(p)) park(); return real(p, a); }
int execvp(const char *p, char *const a[]) { NEXT(execvp); if (take_over(p)) park(); return real(p, a); }
#define ARGS(a0) char *v[32]; int n = 0; va_list ap; va_start(ap, a0); v[n++] = (char *)a0; \
    while (n < 31 && v[n - 1]) { v[n] = va_arg(ap, char *); n++; } \
    va_end(ap); v[31] = NULL
int execl(const char *p, const char *a0, ...)  { ARGS(a0); return execv(p, v); }
int execlp(const char *p, const char *a0, ...) { ARGS(a0); return execvp(p, v); }
int system(const char *c) { NEXT(system); if (c && !strncmp(c, "poweroff", 8) && take_over("poweroff")) return 0; return real(c); }
int posix_spawnp(pid_t *pid, const char *p, const posix_spawn_file_actions_t *f, const posix_spawnattr_t *at,
                 char *const a[], char *const e[]) {
    NEXT(posix_spawnp);
    if (take_over(p)) p = "true";             // the caller still gets a child that ends well
    return real(pid, p, f, at, a, e);
}

static void *power_watch(void *arg) {         // our own reader of the power key: stamps the time of each press
    (void)arg;
    char path[32], name[64];
    int fd = -1;
    for (int i = 0; i < 8 && fd < 0; i++) {   // the node's number is not fixed: find it by name
        snprintf(path, sizeof path, "/dev/input/event%d", i);
        int f = open(path, O_RDONLY | O_CLOEXEC);
        if (f < 0) continue;
        if (ioctl(f, EVIOCGNAME(sizeof name), name) > 0 && (strstr(name, "pwrkey") || !strcmp(name, "gpio-keys"))) fd = f;
        else close(f);
    }
    struct input_event e;
    while (fd >= 0 && read(fd, &e, sizeof e) == (ssize_t)sizeof e)
        if (e.type == EV_KEY && e.code == KEY_POWER && e.value == 1) {
            int s = open(pwr_stamp(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
            if (s >= 0) { futimens(s, NULL); close(s); }
        }
    return NULL;
}

static void put(char *at, const char *text, unsigned flags) {
    long page = sysconf(_SC_PAGESIZE);
    char *from = (char *)((unsigned long)at & ~(page - 1));
    size_t len = (size_t)(at + strlen(text) + 1 - from);
    int prot = PROT_READ | (flags & PF_X ? PROT_EXEC : 0);
    if (mprotect(from, len, prot | PROT_WRITE)) return;
    strcpy(at, text);
    mprotect(from, len, prot);
}

// The app's own "Shutdown / Do you want to shut down?" box. Both texts sit in 16-byte-aligned slots with room to spare.
static int reword(struct dl_phdr_info *info, size_t size, void *found) {
    (void)size;
    static const char ask[] = "Do you want to shut down?";
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *h = &info->dlpi_phdr[i];
        if (h->p_type != PT_LOAD || (h->p_flags & PF_W) || !(h->p_flags & PF_R)) continue;
        char *base = (char *)(info->dlpi_addr + h->p_vaddr);
        char *q = memmem(base, h->p_filesz, ask, sizeof ask);
        if (!q || q - base < 16 || memcmp(q - 16, "Shutdown\0\0\0\0\0\0\0", 16)) continue;
        put(q - 16, "Boot menu", h->p_flags);
        put(q, "Go back to the boot menu?", h->p_flags);
        *(int *)found = 1;
    }
    return 1;                                 // the first object is the program itself: nothing else is looked at
}

__attribute__((constructor)) static void power_setup(void) {
    int found = 0;
    if (!getenv("HSMK_POWER")) return;
    dl_iterate_phdr(reword, &found);
    pthread_t t;
    if (found && !pthread_create(&t, NULL, power_watch, NULL)) pthread_detach(t);
}
