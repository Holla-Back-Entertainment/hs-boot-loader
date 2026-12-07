// HS Boot: the card's boot menu. Runs from /tmp (the card is noexec) after boot.sh stops stock.
//   hsboot pick <autorun dir> <state file>    menu on screen; prints id, start script, folder, kind (4 lines;
//                                             kind = builtin, native or autorun: see menu.h)
//   hsboot list <autorun dir> <state file>    same entries and default, no hardware (lab / debug)
//   hsboot started <state file> <id>          before an entry starts (counts it as unconfirmed)
//   hsboot ok <state file> <id>               the entry ran long enough: not a crash
//   hsboot splash <title> <status>            loading / shutting-down screen, then exit
//   hsboot notice <title> <line> [seconds]    a two-line message screen (e.g. after an update), held for seconds
//                                             (on 1.4 the DRM picture goes when hsboot exits), then exit
//   hsboot manage <autorun dir> <pins file>   the Manage screens: hide, show, restore or remove an os/ folder.
//                                             Exit 0 = back to the menu, 2 = no screen/panel. Pins lock entries.
//   hsboot manage-list <autorun dir> <pins>   the same list, no hardware: "id|name|hidden unfinished locked restorable"
//   hsboot manage-do <autorun dir> <pins> hide|show|remove|restore <id>   one action, no hardware (checks, lab)
//   hsboot surface-busy                       exit 0 and print "pid name" when a process holds the surface MIDI port,
//                                             1 when none does, 2 when there is no surface (boot.sh: "is an OS up?")
// HSBOOT_HEADLESS=1 makes pick print the default at once without hardware (boot.sh dry runs).
// Panel: data encoder turns (CC 100) or pads pick, encoder push (note 111) starts.
// The default entry starts after HSBOOT_TIMEOUT seconds (5) unless something is touched; once the user browses it starts
// after HSBOOT_TIMEOUT_BROWSE quiet seconds (20, 0 = never; every touch restarts it). The countdown shows whichever is running.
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
#include "managedraw.h"


static volatile sig_atomic_t quit;
static void on_sig(int s) { (void)s; quit = 1; }

static Entry ent[MAX_ENTRIES];
static int n, sel, fallback;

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
    const char *tb = getenv("HSBOOT_TIMEOUT_BROWSE");   // s of quiet after the user starts browsing before the shown entry starts (0 = wait for a pick)
    long browse_ms = (tb ? atol(tb) : 20) * 1000;
    int noauto = na && na[0];
    long deadline = noauto ? 0 : t0 + timeout_ms;         // 0 = no auto-start
    int touched = noauto, chosen = 0, shown = -1, lit = -1;
    char theme[sizeof ent[0].dir + 24];
    int len = snprintf(theme, sizeof theme, "%s/boot/carousel", autorun);
    int carousel = len >= 0 && (size_t)len < sizeof theme && access(theme, F_OK) == 0;
    int frame = -1, previous_slide = 0, slide_direction = 0;
    long slide_start = t0;
    MidiIn in = {0};
    while (!quit && !chosen) {
        int cd = deadline ? (int)((deadline - now_ms() + 999) / 1000) : 0;
        if (deadline && cd <= 0) { chosen = 1; break; }
        long now = now_ms();
        int phase = carousel ? (int)(((now - t0) / 85) % 24) : -1;
        long step = (now - slide_start) / 24;
        int slide = step < CAROUSEL_STEPS
            ? (int)(slide_direction * CAROUSEL_SPACING * (CAROUSEL_STEPS - step) / CAROUSEL_STEPS)
            : 0;
        if (cd != shown || sel != lit || phase != frame || slide != previous_slide) {
            boot_draw(ent, n, sel, fallback, cd, 0, phase, slide);
            fb_flush();
            if (sel != lit) lights(0);
            shown = cd;
            lit = sel;
            frame = phase;
            previous_slide = slide;
        }
        struct pollfd q = {panel, POLLIN, 0};
        if (poll(&q, 1, carousel ? 24 : 100) <= 0) continue;
        unsigned char b[256]; ssize_t r = read(panel, b, sizeof b);
        for (ssize_t i = 0; i < r && !chosen; i++) {
            if (!midi_feed(&in, b[i])) continue;
            int before = sel;
            int h = menu_input(in.m, n, &sel);
            if (carousel && sel != before) {
                if (in.m[0] == 0xB0) slide_direction = in.m[2] < 64 ? 1 : -1;
                else slide_direction = sel > before ? 1 : -1;
                slide_start = now_ms();
            }
            if (h && !touched)                                       // say what stopped the countdown (boot.log)
                fprintf(stderr, "hsboot: input %02X %02X %02X after %ld ms\n", in.m[0], in.m[1], in.m[2], now_ms() - t0);
            if (h == 1) { touched = 1; deadline = noauto || !browse_ms ? 0 : now_ms() + browse_ms; }
            else if (h == 2) chosen = 1;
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

static int file_text(const char *path, char *text, size_t size) {
    FILE *file = fopen(path, "r");
    if (!file) return 0;
    int ok = fgets(text, size, file) != NULL;
    if (!ok) text[0] = 0;
    fclose(file);
    return 1;
}

static int sd_access(int confirm, const char *lun, const char *udc) {
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig);
    if (confirm) panel = open_card("Control Surface");
    if ((confirm && panel < 0) || fb_open() < 0) return 2;
    th_reset();
    fill(0, 0, SCR_W, SCR_H, CO_BG);
    C(FM, 0, 60, SCR_W, "Update", CO_ACCENT);
    C(FM, 0, 96, SCR_W, confirm ? "Connect your computer by USB" : "The card is open on your computer", CO_INK);
    C(FM, 0, 120, SCR_W, "Go to hsdsb.app/update", CO_INK);
    C(FM, 0, 144, SCR_W, "Eject when done", CO_INK);
    C(FS, 0, 176, SCR_W, confirm ? "PUSH to update   TURN to cancel" : "Menu returns after eject or USB disconnect", CO_INK2);
    fb_flush();
    if (confirm) {
        panel_init();
        MidiIn midi = {0};
        int selected = 0;
        while (!quit) {
            struct pollfd input = {panel, POLLIN, 0};
            if (poll(&input, 1, 100) <= 0) continue;
            unsigned char b[64];
            ssize_t count = read(panel, b, sizeof b);
            for (ssize_t i = 0; i < count; i++) {
                if (!midi_feed(&midi, b[i])) continue;
                int action = menu_input(midi.m, 1, &selected);
                if (action) return action == 2 ? 0 : 1;
            }
        }
        return 1;
    }
    int connected = 0;
    while (!quit) {
        char state[32], disk[80];
        if (!file_text(lun, disk, sizeof disk) || !disk[0] || disk[0] == '\n') return 0;
        if (!file_text(udc, state, sizeof state)) return 2;
        if (!strcmp(state, "configured\n")) connected = 1;
        else if (connected && !strcmp(state, "not attached\n")) return 0;
        poll(NULL, 0, 250);
    }
    return 2;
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

static int notice(const char *title, const char *line, int seconds) {   // a two-line message, e.g. "Update installed"
    if (fb_open() < 0) return 2;
    th_reset();
    fill(0, 0, SCR_W, SCR_H, CO_BG);
    C(FM, 0, 96, SCR_W, title, CO_ACCENT);
    C(FM, 0, 132, SCR_W, line, CO_INK);
    fb_flush();
    if (seconds > 0) poll(NULL, 0, seconds * 1000);
    return 0;
}

// ---------- Manage (manage.h / managedraw.h) ----------
static int mg_wait_input(MidiIn *in, int *sel, int rows) {          // one menu_input result != 0, or -1 on a signal
    while (!quit) {
        struct pollfd q = {panel, POLLIN, 0};
        if (poll(&q, 1, 100) <= 0) continue;
        unsigned char b[64]; ssize_t r = read(panel, b, sizeof b);
        for (ssize_t i = 0; i < r; i++) {
            if (!midi_feed(in, b[i])) continue;
            int h = menu_input(in->m, rows, sel);
            if (h) return h;
        }
    }
    return -1;
}

static int manage(const char *autorun, const char *pins) {
    static MgCard card;
    static MgEntry e[MG_MAX];
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGPIPE, SIG_IGN);
    mg_open(&card, autorun, pins);
    char p[600]; snprintf(p, sizeof p, "%s/boot/sd-access.sh", autorun);
    int update = !access(p, R_OK);
    for (int i = 0; i < 20 && (panel = open_card("Control Surface")) < 0; i++) poll(NULL, 0, 100);
    if (panel < 0 || fb_open() < 0) return 2;
    panel_init();
    MidiIn in = {0};
    char note[96] = "", err[96];
    int sel = 0;
    while (!quit) {
        int n = mg_list(&card, e, MG_MAX);
        if (sel > n) sel = n;
        mg_draw_list(e, n, sel, note, update); fb_flush();
        int h = mg_wait_input(&in, &sel, n + 1);
        if (h < 0) break;
        if (h == 1) { note[0] = 0; continue; }
        if (sel == n) return 0;                                      // Back to the menu
        MgEntry cur = e[sel];
        int act[8], na = mg_actions(&cur, act), a = 0;
        char anote[96] = "";
        for (int done = 0; !done && !quit; ) {
            mg_draw_actions(&cur, act, na, a, anote); fb_flush();
            if ((h = mg_wait_input(&in, &a, na)) < 0) break;
            if (h == 1) continue;
            int what = act[a], rc = 0;
            if (what == MA_BACK) break;
            if (what == MA_REMOVE || what == MA_RESTORE) {           // asked again; Cancel first, so a double push cancels
                int yes = 0;
                for (;;) {
                    mg_draw_confirm(&cur, what, yes); fb_flush();
                    if ((h = mg_wait_input(&in, &yes, 2)) != 1) break;
                }
                if (h != 2 || yes != 1) continue;
                mg_draw_busy(what == MA_REMOVE ? "Removing..." : "Restoring..."); fb_flush();
                rc = what == MA_REMOVE ? mg_remove(&card, cur.id, err, sizeof err) : mg_restore(&card, cur.id, err, sizeof err);
            } else rc = mg_hide(&card, cur.id, what == MA_HIDE, err, sizeof err);
            fprintf(stderr, "hsboot manage: %s %s: %s\n", MA_LABEL[what], cur.id, rc ? err : "done");
            if (rc) { snprintf(anote, sizeof anote, "%s", err); continue; }
            snprintf(note, sizeof note, "%s %s", what == MA_HIDE ? "Hidden:" : what == MA_SHOW ? "Shown:" :
                     what == MA_REMOVE ? "Removed:" : "Restored:", cur.name);
            done = 1;
        }
    }
    return quit ? 2 : 0;
}

static int manage_list(const char *autorun, const char *pins) {
    static MgCard card;
    static MgEntry e[MG_MAX];
    mg_open(&card, autorun, pins);
    int n = mg_list(&card, e, MG_MAX);
    for (int i = 0; i < n; i++)
        printf("%s|%s|%s%s%s%s\n", e[i].id, e[i].name, e[i].hidden ? "hidden " : "", e[i].unfinished ? "unfinished " : "",
               e[i].locked ? "locked " : "", e[i].restorable ? "restorable" : "");
    return 0;
}

static int manage_do(const char *autorun, const char *pins, const char *what, const char *id) {
    static MgCard card;
    char err[96] = "";
    mg_open(&card, autorun, pins);
    int rc = !strcmp(what, "hide") ? mg_hide(&card, id, 1, err, sizeof err) : !strcmp(what, "show") ? mg_hide(&card, id, 0, err, sizeof err)
           : !strcmp(what, "remove") ? mg_remove(&card, id, err, sizeof err) : !strcmp(what, "restore") ? mg_restore(&card, id, err, sizeof err)
           : (snprintf(err, sizeof err, "unknown action"), -1);
    if (rc) fprintf(stderr, "hsboot manage: %s %s: %s\n", what, id, err);
    return rc ? 1 : 0;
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
    if ((argc == 4 || argc == 5) && !strcmp(argv[1], "notice")) return notice(argv[2], argv[3], argc == 5 ? atoi(argv[4]) : 0);
    if (argc == 3 && !strcmp(argv[1], "sd-access") && !strcmp(argv[2], "confirm"))
        return sd_access(1, NULL, NULL);
    if (argc == 5 && !strcmp(argv[1], "sd-access") && !strcmp(argv[2], "wait"))
        return sd_access(0, argv[3], argv[4]);
    if (argc == 4 && !strcmp(argv[1], "manage")) return manage(argv[2], argv[3]);
    if (argc == 4 && !strcmp(argv[1], "manage-list")) return manage_list(argv[2], argv[3]);
    if (argc == 6 && !strcmp(argv[1], "manage-do")) return manage_do(argv[2], argv[3], argv[4], argv[5]);
    if (argc == 4 && !strcmp(argv[1], "pick")) return pick(argv[2], argv[3]);
    if (argc == 4 && !strcmp(argv[1], "list")) return list(argv[2], argv[3]);
    if (argc == 4 && !strcmp(argv[1], "started")) return mark(argv[2], argv[3], 0);
    if (argc == 4 && !strcmp(argv[1], "ok")) return mark(argv[2], argv[3], 1);
    fprintf(stderr, "usage: hsboot pick|list <autorun dir> <state file> | started|ok <state file> <id> | splash <title> <status> | notice <title> <line> [seconds] | manage|manage-list <autorun dir> <pins> | manage-do <autorun dir> <pins> <action> <id> | surface-busy\n");
    return 1;
}
