// HS Boot: the card's boot menu. Runs from /tmp (the card is noexec) after boot.sh stops stock.
//   hsboot pick <autorun dir> <state file>    menu on screen; prints id, start script, folder, kind (4 lines;
//                                             kind = builtin, native or autorun: see menu.h)
//   hsboot list <autorun dir> <state file>    same entries and default, no hardware (lab / debug)
//   hsboot started <state file> <id>          before an entry starts (counts it as unconfirmed)
//   hsboot ok <state file> <id>               the entry ran long enough: not a crash
//   hsboot splash <title> <status>            loading / shutting-down screen, then exit
//   hsboot surface-busy                       exit 0 and print "pid name" when a process holds the surface MIDI port,
//                                             1 when none does, 2 when there is no surface (boot.sh: "is an OS up?")
// HSBOOT_HEADLESS=1 makes pick print the default at once without hardware (boot.sh dry runs).
// Panel: data encoder turns (CC 100) or pads pick, encoder push (note 111) starts.
// The default entry starts after HSBOOT_TIMEOUT seconds (5) unless something is touched.
// HSBOOT_NOAUTO=1 (non-empty): no auto-start, the menu waits for a pick (boot.sh sets it after an OS was left with SHIFT+STOP).
// Exit 0 = chosen, 1 = usage, 2 = no screen/panel (boot.sh then starts stock).
#include <ctype.h>
#include <dirent.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "../hw.h"
#include "menu.h"
#include "bootdraw.h"

#define PUSH_NOTE 111
#define ENC_CC 100
static const unsigned char PAD_NOTES[16] = {37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53};  // pad 1 = bottom-left

static volatile sig_atomic_t quit;
static void on_sig(int s) { (void)s; quit = 1; }

static Entry ent[MAX_ENTRIES];
static int n, sel, fallback;

static void draw(int countdown, int starting) {
    boot_draw(ent, n, sel, fallback, countdown, starting);
    fb_flush();
}

static void lights(int off) {
    for (int p = 0; p < 16; p++) {
        if (off || p >= n) pad_colour(p, 0, 0, 0);
        else if (p == sel) pad_colour(p, PADPAL[2].led[0], PADPAL[2].led[1], PADPAL[2].led[2]);   // gold: the theme accent
        else pad_colour(p, 10, 8, 22);                                // bruised indigo
    }
}

static int pick(const char *autorun, const char *statef) {
    BootState st; state_load(statef, &st);
    n = entries_load(autorun, ent, MAX_ENTRIES);
    sel = boot_default(ent, n, &st, &fallback);
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGPIPE, SIG_IGN);
    if (getenv("HSBOOT_HEADLESS")) {                 // no screen or panel: the default, at once (boot.sh dry runs)
        printf("%s\n%s\n%s\n%s\n", ent[sel].id, ent[sel].start, ent[sel].dir, kind_name(ent[sel].kind));
        return 0;
    }
    for (int i = 0; i < 20 && (panel = open_card("Control Surface")) < 0; i++) poll(NULL, 0, 100);   // stock may still be letting go
    if (panel < 0 || fb_open() < 0) return 2;
    panel_init();
    const char *t = getenv("HSBOOT_TIMEOUT");
    long timeout_ms = (t ? atol(t) : 5) * 1000, t0 = now_ms();
    const char *na = getenv("HSBOOT_NOAUTO");
    int touched = na && na[0], chosen = 0, shown = -1, lit = -1;
    MidiIn in = {0};
    while (!quit && !chosen) {
        int cd = touched ? 0 : (int)((timeout_ms - (now_ms() - t0) + 999) / 1000);
        if (!touched && cd <= 0) { chosen = 1; break; }
        if (cd != shown || sel != lit) { draw(cd, 0); if (sel != lit) lights(0); shown = cd; lit = sel; }
        struct pollfd q = {panel, POLLIN, 0};
        if (poll(&q, 1, 100) <= 0) continue;
        unsigned char b[256]; ssize_t r = read(panel, b, sizeof b);
        for (ssize_t i = 0; i < r && !chosen; i++) {
            if (!midi_feed(&in, b[i])) continue;
            int st_ = in.m[0] & 0xF0, ch = in.m[0] & 0x0F, on = st_ == 0x90 && in.m[2];
            if (st_ == 0xB0 && ch == 0 && in.m[1] == ENC_CC) {
                int d = in.m[2] < 64 ? in.m[2] : in.m[2] - 128;
                sel = (sel + (d > 0 ? 1 : d < 0 ? -1 : 0) + n) % n;
                touched = 1;
            } else if (on && ch == 0 && in.m[1] == PUSH_NOTE) {
                chosen = 1;
            } else if (on && ch == 9) {
                for (int p = 0; p < 16; p++) if (PAD_NOTES[p] == in.m[1] && p < n) { sel = p; touched = 1; }
            }
        }
    }
    if (quit) { lights(1); return 2; }
    lights(1);
    if (strcmp(ent[sel].id, ID_STOCK)) boot_splash(ent[sel].name, "Loading"); else boot_splash("", "Starting stock");
    fb_flush();
    printf("%s\n%s\n%s\n%s\n", ent[sel].id, ent[sel].start, ent[sel].dir, kind_name(ent[sel].kind));
    fprintf(stderr, "hsboot: chose %s%s\n", ent[sel].id, touched ? "" : " (timeout)");
    return 0;
}

static int list(const char *autorun, const char *statef) {
    BootState st; state_load(statef, &st);
    n = entries_load(autorun, ent, MAX_ENTRIES);
    int d = boot_default(ent, n, &st, &fallback);
    for (int i = 0; i < n; i++)
        printf("%c %-8s %-20s %-8s %-7s %s\n", i == d ? '*' : ' ', ent[i].id, ent[i].name, ent[i].version, kind_name(ent[i].kind), ent[i].start);
    if (fallback) printf("fallback: %s crashed %d times in a row\n", st.pending, st.crashes);
    return 0;
}

static int mark(const char *statef, const char *id, int ok) {
    BootState st; state_load(statef, &st);
    if (ok) state_ok(&st, id); else state_started(&st, id);
    return state_save(statef, &st) ? 1 : 0;
}

static int splash(const char *title, const char *status) {
    if (fb_open() < 0) return 2;
    boot_splash(title, status);
    fb_flush();
    return 0;
}

// Port of SampleBoot's surface_busy() (MIT, Paxi / pxcm; see boot/NOTICE.txt): any OS reads the surface, whatever its
// process is called, so a process holding one of the Control Surface card's MIDI devices means an OS is up.
static int surface_busy(void) {
    FILE *f = fopen("/proc/asound/cards", "r");
    if (!f) return 2;
    char line[256]; int card = -1;
    while (fgets(line, sizeof line, f)) { int c; if (sscanf(line, " %d [", &c) == 1 && strstr(line, "Control Surface")) { card = c; break; } }
    fclose(f);
    if (card < 0) return 2;
    dev_t devs[8]; int nd = 0;
    for (int dev = 0; dev < 8; dev++) {
        char p[64]; struct stat st;
        snprintf(p, sizeof p, "/dev/snd/midiC%dD%d", card, dev);
        if (!stat(p, &st)) devs[nd++] = st.st_rdev;
    }
    if (!nd) return 2;
    pid_t self = getpid();
    DIR *proc = opendir("/proc");
    struct dirent *pe;
    while (proc && (pe = readdir(proc))) {
        if (!isdigit((unsigned char)pe->d_name[0]) || atoi(pe->d_name) == self) continue;
        char fdd[300]; snprintf(fdd, sizeof fdd, "/proc/%s/fd", pe->d_name);
        DIR *fds = opendir(fdd);
        struct dirent *fe;
        while (fds && (fe = readdir(fds))) {
            if (fe->d_name[0] == '.') continue;
            char fp[600]; struct stat st;
            snprintf(fp, sizeof fp, "%s/%s", fdd, fe->d_name);
            if (stat(fp, &st) || !S_ISCHR(st.st_mode)) continue;
            for (int k = 0; k < nd; k++) if (st.st_rdev == devs[k]) {
                char comm[64] = "", cp[300]; snprintf(cp, sizeof cp, "/proc/%s/comm", pe->d_name);
                FILE *c = fopen(cp, "r");
                if (c) { if (fgets(comm, sizeof comm, c)) comm[strcspn(comm, "\n")] = 0; fclose(c); }
                printf("%s %s\n", pe->d_name, comm);
                closedir(fds); closedir(proc);
                return 0;
            }
        }
        if (fds) closedir(fds);
    }
    if (proc) closedir(proc);
    return 1;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "surface-busy")) return surface_busy();
    if (argc == 4 && !strcmp(argv[1], "splash")) return splash(argv[2], argv[3]);
    if (argc == 4 && !strcmp(argv[1], "pick")) return pick(argv[2], argv[3]);
    if (argc == 4 && !strcmp(argv[1], "list")) return list(argv[2], argv[3]);
    if (argc == 4 && !strcmp(argv[1], "started")) return mark(argv[2], argv[3], 0);
    if (argc == 4 && !strcmp(argv[1], "ok")) return mark(argv[2], argv[3], 1);
    fprintf(stderr, "usage: hsboot pick|list <autorun dir> <state file> | started|ok <state file> <id> | splash <title> <status> | surface-busy\n");
    return 1;
}
