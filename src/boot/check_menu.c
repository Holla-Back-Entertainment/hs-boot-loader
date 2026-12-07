// Self-check for menu.c: os.json parsing, folder scan, last choice and crash fallback.
// Runs on the build host (build.sh). Uses a temporary autorun folder under $TMPDIR or /tmp.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "menu.h"
#include "manage.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void put(const char *path, const char *s) { FILE *f = fopen(path, "w"); if (f) { fputs(s, f); fclose(f); } }

static void check_json(void) {
    char n[32], v[16], s[64];
    CHECK(!osjson_parse("{\"name\":\"Foo OS\",\"version\":\"1.2\",\"start\":\"run.sh\"}", n, sizeof n, v, sizeof v, s, sizeof s));
    CHECK(!strcmp(n, "Foo OS") && !strcmp(v, "1.2") && !strcmp(s, "run.sh"));
    // whitespace, unknown keys of every type, escapes, missing version
    CHECK(!osjson_parse(" {\n \"x\": [1, {\"a\": \"}\"}], \"start\" : \"bin/go.sh\", \"n\": -1.5e3,\n"
                        " \"ok\": true, \"name\": \"A\\\"B\\u0041\\u00e9\" }\n", n, sizeof n, v, sizeof v, s, sizeof s));
    CHECK(!strcmp(n, "A\"BA?") && v[0] == 0 && !strcmp(s, "bin/go.sh"));
    // a long name is cut to fit, a long start path is refused
    CHECK(!osjson_parse("{\"name\":\"0123456789012345678901234567890123456789\",\"start\":\"s\"}", n, sizeof n, v, sizeof v, s, sizeof s));
    CHECK(strlen(n) == sizeof n - 1);
    char big[200] = "{\"name\":\"x\",\"start\":\""; memset(big + strlen(big), 'a', 100); strcat(big, "\"}");
    CHECK(osjson_parse(big, n, sizeof n, v, sizeof v, s, sizeof s));
    // refused: missing fields, escapes out of the folder, wrong types, broken JSON
    const char *bad[] = {"", "{}", "[]", "{\"name\":\"x\"}", "{\"start\":\"s\"}",
                         "{\"name\":\"x\",\"start\":\"/bin/sh\"}", "{\"name\":\"x\",\"start\":\"../x.sh\"}",
                         "{\"name\":\"x\",\"start\":\"a/../../b\"}", "{\"name\":1,\"start\":\"s\"}",
                         "{\"name\":\"x\",\"start\":\"s\"", "{\"name\":\"x\" \"start\":\"s\"}",
                         "{\"name\":\"x\",\"start\":\"s\",}", "{\"name\":\"x\\q\",\"start\":\"s\"}",
                         "{\"name\":\"x\",\"start\":\"s\",\"y\":[1,2}"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
        if (!osjson_parse(bad[i], n, sizeof n, v, sizeof v, s, sizeof s)) { fprintf(stderr, "FAIL accepted: %s\n", bad[i]); fails++; }
}

static void check_entries(const char *root) {
    char p[600];
    snprintf(p, sizeof p, "%s/boot", root); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/boot/hs-akai.sh", root);   put(p, "exit 0\n");
    snprintf(p, sizeof p, "%s/os", root); mkdir(p, 0755);
    const char *dirs[] = {"zeta", "alpha", "broken", "nostart", "stock", ".hidden", "gamma"};
    for (size_t i = 0; i < sizeof dirs / sizeof *dirs; i++) { snprintf(p, sizeof p, "%s/os/%s", root, dirs[i]); mkdir(p, 0755); }
    snprintf(p, sizeof p, "%s/os/zeta/os.json", root);   put(p, "{\"name\":\"Zeta\",\"version\":\"0.1\",\"start\":\"start.sh\"}");
    snprintf(p, sizeof p, "%s/os/zeta/start.sh", root);  put(p, "exit 0\n");
    snprintf(p, sizeof p, "%s/os/alpha/os.json", root);  put(p, "{\"name\":\"Alpha\",\"start\":\"go.sh\"}");
    snprintf(p, sizeof p, "%s/os/alpha/go.sh", root);    put(p, "exit 0\n");
    snprintf(p, sizeof p, "%s/os/broken/os.json", root); put(p, "{\"name\":");
    snprintf(p, sizeof p, "%s/os/nostart/os.json", root); put(p, "{\"name\":\"N\",\"start\":\"none.sh\"}");
    snprintf(p, sizeof p, "%s/os/stock/os.json", root);  put(p, "{\"name\":\"Fake stock\",\"start\":\"s.sh\"}");
    snprintf(p, sizeof p, "%s/os/stock/s.sh", root);     put(p, "exit 0\n");
    snprintf(p, sizeof p, "%s/os/gamma/os.json", root);  put(p, "{\"name\":\"Gamma\",\"start\":\"g.sh\"}");
    snprintf(p, sizeof p, "%s/os/gamma/g.sh", root);     put(p, "exit 0\n");
    snprintf(p, sizeof p, "%s/os/gamma/hs-hidden", root); put(p, "");   // valid, but hidden by the marker
    snprintf(p, sizeof p, "%s/os/file.json", root);      put(p, "{}");

    Entry e[MAX_ENTRIES];
    int n = entries_load(root, e, MAX_ENTRIES);
    CHECK(n == 4);                                       // HS AKAI, Alpha, Zeta, Stock
    if (n == 4) {
        CHECK(!strcmp(e[0].id, ID_HSAKAI) && !strcmp(e[1].id, "alpha") && !strcmp(e[2].id, "zeta") && !strcmp(e[3].id, ID_STOCK));
        CHECK(!strcmp(e[3].name, "Stock") && e[3].start[0] == 0);
        snprintf(p, sizeof p, "%s/os/zeta/start.sh", root); CHECK(!strcmp(e[2].start, p));
        snprintf(p, sizeof p, "%s/boot/hs-akai.sh", root);    CHECK(!strcmp(e[0].start, p));
        CHECK(!strcmp(e[2].version, "0.1"));
    }
    Entry small[3];                                      // a full menu keeps HS AKAI and Stock
    CHECK(entries_load(root, small, 3) == 3 && !strcmp(small[2].id, ID_STOCK));
    char none[600]; snprintf(none, sizeof none, "%s/missing", root);
    CHECK(entries_load(none, e, MAX_ENTRIES) == 1 && !strcmp(e[0].id, ID_STOCK));   // an empty card: Stock
}

// The HS OS card: no boot/hs-akai.sh, one os/hs-os folder. Menu = HS OS, Stock.
static void check_hs_os_card(const char *root) {
    char card[600], p[700], sf[700];
    snprintf(card, sizeof card, "%s/hs-os-card", root); mkdir(card, 0755);
    snprintf(p, sizeof p, "%s/os", card); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/os/hs-os", card); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/os/hs-os/os.json", card);  put(p, "{\"name\":\"D.S.B\",\"version\":\"M0\",\"start\":\"start.sh\"}");
    snprintf(p, sizeof p, "%s/os/hs-os/start.sh", card); put(p, "exit 0\n");
    snprintf(sf, sizeof sf, "%s/hs-boot.state", card);

    Entry e[MAX_ENTRIES]; int fb, n = entries_load(card, e, MAX_ENTRIES);
    CHECK(n == 2);
    if (n != 2) return;
    CHECK(!strcmp(e[0].id, "hs-os") && !strcmp(e[0].name, "D.S.B") && !strcmp(e[0].start, p) && !strcmp(e[1].id, ID_STOCK));
    BootState s;
    state_load(sf, &s); CHECK(boot_default(e, n, &s, &fb) == 0 && !fb);        // a fresh card starts HS OS
    state_started(&s, "hs-os"); state_ok(&s, "hs-os");                           // SHIFT+STOP: not a crash
    CHECK(!state_save(sf, &s)); state_load(sf, &s);
    CHECK(s.crashes == 0 && boot_default(e, n, &s, &fb) == 0 && !fb);
    state_started(&s, "hs-os"); CHECK(!state_save(sf, &s)); state_load(sf, &s);  // one crash: HS OS again
    CHECK(s.crashes == 1 && boot_default(e, n, &s, &fb) == 0 && !fb);
    state_started(&s, "hs-os"); CHECK(!state_save(sf, &s)); state_load(sf, &s);  // two in a row: Stock
    CHECK(s.crashes == 2 && boot_default(e, n, &s, &fb) == 1 && fb);
}

static void check_state(const char *root) {
    char sf[600]; snprintf(sf, sizeof sf, "%s/hs-boot.state", root);
    Entry e[MAX_ENTRIES]; int n = entries_load(root, e, MAX_ENTRIES), fb;
    BootState s;

    state_load(sf, &s);                                  // no file: HS AKAI, no fallback
    CHECK(s.last[0] == 0 && s.crashes == 0);
    CHECK(boot_default(e, n, &s, &fb) == 0 && !fb);

    state_started(&s, "zeta"); CHECK(!state_save(sf, &s));
    state_load(sf, &s);                                  // one unconfirmed start: still Zeta
    CHECK(!strcmp(s.last, "zeta") && !strcmp(s.pending, "zeta") && s.crashes == 1);
    CHECK(boot_default(e, n, &s, &fb) == 2 && !fb);

    state_ok(&s, "zeta"); CHECK(s.crashes == 0 && s.pending[0] == 0);
    state_started(&s, "zeta");                           // crash, healthy run, crash: never two in a row
    CHECK(boot_default(e, n, &s, &fb) == 2 && !fb);

    state_started(&s, "zeta"); CHECK(!state_save(sf, &s)); state_load(sf, &s);
    CHECK(s.crashes == 2 && boot_default(e, n, &s, &fb) == n - 1 && fb);   // two in a row: Stock

    state_started(&s, ID_HSAKAI);                          // another entry starts its own count
    CHECK(!strcmp(s.pending, ID_HSAKAI) && s.crashes == 1 && boot_default(e, n, &s, &fb) == 0 && !fb);
    state_ok(&s, "zeta"); CHECK(s.crashes == 1);         // ok for a different entry changes nothing

    state_started(&s, ID_STOCK);                         // stock never counts, and is remembered
    CHECK(s.crashes == 0 && s.pending[0] == 0 && boot_default(e, n, &s, &fb) == n - 1 && !fb);

    put(sf, "last=gone\ncrashes=-4\njunk\n");            // a removed entry or junk falls back to HS AKAI
    state_load(sf, &s);
    CHECK(s.crashes == 0 && boot_default(e, n, &s, &fb) == 0 && !fb);
    snprintf(sf, sizeof sf, "%s/no/such/dir/state", root);
    CHECK(state_save(sf, &s) != 0);                      // write errors are reported
}

// D.S.B Boot: HS FX built-in, both folder kinds, the start-script rule, name fallbacks, art, 32+ entries.
static void mk(const char *root, const char *rel) { char p[900]; snprintf(p, sizeof p, "%s/%s", root, rel); mkdir(p, 0755); }
static void putf(const char *root, const char *rel, const char *s) { char p[900]; snprintf(p, sizeof p, "%s/%s", root, rel); put(p, s); }

static void check_dsb_boot(const char *tmp) {
    char card[600], p[900], name[40], sub[32], sc[64];
    snprintf(card, sizeof card, "%s/dsb-card", tmp); mkdir(card, 0755);
    mk(card, "boot"); mk(card, "boot/art"); mk(card, "os");
    putf(card, "boot/hs-fx.sh", "exit 100\n");
    putf(card, "boot/art/hs-fx.png", "png");
    putf(card, "boot/art/stock.png", "png");
    // a release autorun folder whose autorun.json names launcher.sh (MPC Simple's shape), with a dsb-record.txt
    mk(card, "os/MPC Thing");
    putf(card, "os/MPC Thing/autorun.json", "{\"value0\":{\"scripts\":[{\"path\":\"launcher.sh\",\"askQuestion\":false}],\"files\":[]}}");
    putf(card, "os/MPC Thing/launcher.sh", "exit 0\n");
    putf(card, "os/MPC Thing/dsb-record.txt", "\xEF\xBB\xBF  Thing OS \r\n v1.2 beta\r\nignored\n");
    putf(card, "os/MPC Thing/dsb-record.png", "png");
    // autorun.json naming a missing file, then an absolute and a ".." path: autorun.sh wins; sampleboot.txt names it
    mk(card, "os/qol");
    putf(card, "os/qol/autorun.json", "{\"value0\":{\"scripts\":[{\"path\":\"gone.sh\"},{\"path\":\"/bin/sh\"},{\"path\":\"../x.sh\"}]}}");
    putf(card, "os/qol/autorun.sh", "exit 0\n");
    putf(card, "os/qol/sampleboot.txt", "QOL OS 0.3\nrest\n");
    // only autorun.sh, no names: the folder name; an empty dsb-record.txt falls through
    mk(card, "os/bare"); putf(card, "os/bare/autorun.sh", "exit 0\n"); putf(card, "os/bare/dsb-record.txt", "\n\n");
    // nothing to run: skipped; autorun.json with no usable path and no autorun.sh: skipped
    mk(card, "os/empty"); putf(card, "os/empty/readme.txt", "x");
    mk(card, "os/nopath"); putf(card, "os/nopath/autorun.json", "{\"value0\":{\"scripts\":[]}}");
    // native os.json with a dsb-record.txt: the txt names it
    mk(card, "os/native"); putf(card, "os/native/os.json", "{\"name\":\"N\",\"version\":\"1\",\"start\":\"s.sh\"}");
    putf(card, "os/native/s.sh", "exit 0\n"); putf(card, "os/native/dsb-record.txt", "Native Named\n");
    // a folder with both: os.json wins (native); reserved names are never folders
    mk(card, "os/both"); putf(card, "os/both/os.json", "{\"name\":\"Both\",\"start\":\"s.sh\"}"); putf(card, "os/both/s.sh", "x");
    putf(card, "os/both/autorun.sh", "x");
    mk(card, "os/hs-fx"); putf(card, "os/hs-fx/autorun.sh", "x");
    putf(card, "os/mpcqol.conf", "x");                               // a bound root file: not a folder

    CHECK(autorun_script("/no/such/dir", sc, sizeof sc) != 0);
    snprintf(p, sizeof p, "%s/os/MPC Thing", card); CHECK(!autorun_script(p, sc, sizeof sc) && !strcmp(sc, "launcher.sh"));
    snprintf(p, sizeof p, "%s/os/qol", card);       CHECK(!autorun_script(p, sc, sizeof sc) && !strcmp(sc, "autorun.sh"));
    snprintf(p, sizeof p, "%s/os/nopath", card);    CHECK(autorun_script(p, sc, sizeof sc));
    snprintf(p, sizeof p, "%s/os/MPC Thing", card);
    CHECK(label_name(p, "MPC Thing", name, sizeof name, sub, sizeof sub) == 1 && !strcmp(name, "Thing OS") && !strcmp(sub, "v1.2 beta"));
    snprintf(p, sizeof p, "%s/os/qol", card);
    CHECK(label_name(p, "qol", name, sizeof name, sub, sizeof sub) == 2 && !strcmp(name, "QOL OS 0.3") && !sub[0]);
    snprintf(p, sizeof p, "%s/os/bare", card);
    CHECK(label_name(p, "bare", name, sizeof name, sub, sizeof sub) == 0 && !strcmp(name, "bare"));

    Entry e[MAX_ENTRIES];
    int n = entries_load(card, e, MAX_ENTRIES);
    // HS FX, MPC Thing, bare, both, native, qol, Stock (strcmp order: upper case first)
    const char *ids[] = {ID_HSFX, "MPC Thing", "bare", "both", "native", "qol", ID_STOCK};
    CHECK(n == 7);
    for (int i = 0; i < n && i < 7; i++) if (strcmp(e[i].id, ids[i])) { fprintf(stderr, "FAIL entry %d: %s, want %s\n", i, e[i].id, ids[i]); fails++; }
    if (n == 7) {
        CHECK(e[0].kind == KIND_BUILTIN && !strcmp(e[0].name, "HS FX") && strstr(e[0].art, "boot/art/hs-fx.png"));
        snprintf(p, sizeof p, "%s/boot/hs-fx.sh", card); CHECK(!strcmp(e[0].start, p));
        CHECK(e[1].kind == KIND_AUTORUN && !strcmp(e[1].name, "Thing OS") && !strcmp(e[1].version, "v1.2 beta") && strstr(e[1].art, "dsb-record.png"));
        snprintf(p, sizeof p, "%s/os/MPC Thing/launcher.sh", card); CHECK(!strcmp(e[1].start, p));
        CHECK(e[2].kind == KIND_AUTORUN && !strcmp(e[2].name, "bare") && !e[2].art[0]);
        CHECK(e[3].kind == KIND_NATIVE && !strcmp(e[3].name, "Both"));
        CHECK(e[4].kind == KIND_NATIVE && !strcmp(e[4].name, "Native Named") && !strcmp(e[4].version, "1"));
        CHECK(e[5].kind == KIND_AUTORUN && !strcmp(e[5].name, "QOL OS 0.3"));
        CHECK(e[6].kind == KIND_BUILTIN && !strcmp(e[6].name, "Stock") && !e[6].start[0] && strstr(e[6].art, "boot/art/stock.png"));
        CHECK(!strcmp(kind_name(e[1].kind), "autorun") && !strcmp(kind_name(e[3].kind), "native") && !strcmp(kind_name(e[0].kind), "builtin"));
    }

    // 36 more release folders: all 32+ show (HS FX + 41 folders, capped at MAX_ENTRIES with Stock kept last)
    for (int i = 0; i < 36; i++) {
        char rel[64]; snprintf(rel, sizeof rel, "os/z%02d", i); mk(card, rel);
        snprintf(rel, sizeof rel, "os/z%02d/autorun.sh", i); putf(card, rel, "exit 0\n");
    }
    n = entries_load(card, e, MAX_ENTRIES);
    CHECK(n == MAX_ENTRIES && MAX_ENTRIES >= 34 && !strcmp(e[n - 1].id, ID_STOCK) && !strcmp(e[0].id, ID_HSFX));
    int third = 0; for (int i = 0; i < n; i++) third += e[i].kind == KIND_AUTORUN;
    CHECK(third >= 32);
}

// Manage (manage.h): hide/show, locks from pins, remove, restore as os.js restoreOs does, and paths that must be refused.
static int exists(const char *root, const char *rel) { char p[900]; struct stat st; snprintf(p, sizeof p, "%s/%s", root, rel); return !lstat(p, &st); }
static int has_text(const char *root, const char *rel, const char *want) {
    char p[900], b[256] = ""; snprintf(p, sizeof p, "%s/%s", root, rel);
    FILE *f = fopen(p, "r"); if (!f) return 0;
    size_t n = fread(b, 1, sizeof b - 1, f); fclose(f); b[n] = 0;
    return !strcmp(b, want);
}

static void check_manage(const char *tmp) {
    char card[600], dir[700], pins[700], p[900], err[96];
    MgCard c; MgEntry e[MG_MAX];
    // a 1.3 card: os/ in autorun/, hs-rollback/ at the card root
    snprintf(card, sizeof card, "%s/mg card", tmp); mkdir(card, 0755);
    snprintf(dir, sizeof dir, "%s/autorun", card); mkdir(dir, 0755);
    mk(dir, "os"); mk(dir, "boot");
    mk(dir, "os/My OS"); putf(dir, "os/My OS/autorun.sh", "exit 0\n"); putf(dir, "os/My OS/dsb-record.txt", "Mine\n");
    mk(dir, "os/pinned"); putf(dir, "os/pinned/os.json", "{\"name\":\"Pinned\",\"start\":\"s.sh\"}"); putf(dir, "os/pinned/s.sh", "x");
    mk(dir, "os/Shell"); putf(dir, "os/Shell/autorun.sh", "x");                     // pinned as boot/shell.sh, other case
    mk(dir, "os/half"); putf(dir, "os/half/autorun.sh", "x"); putf(dir, "os/half/hs-hidden", "hs-updater");
    mk(dir, "os/STOCK"); putf(dir, "os/STOCK/autorun.sh", "x");                     // reserved in any case: never listed
    snprintf(p, sizeof p, "%s/os/link", dir); if (symlink(card, p)) {}               // a link is never listed or followed
    snprintf(pins, sizeof pins, "%s/pins", tmp);
    put(pins, "0000000000000000000000000000000000000000000000000000000000000000  boot/boot.sh\n"
              "1111111111111111111111111111111111111111111111111111111111111111  os/pinned/s.sh\n"
              "2222222222222222222222222222222222222222222222222222222222222222 *./boot/Shell.sh\n");
    CHECK(!mg_open(&c, dir, pins) && !strcmp(c.card, card) && c.pins_ok);
    int n = mg_list(&c, e, MG_MAX);
    const char *ids[] = {"My OS", "Shell", "half", "pinned"};
    CHECK(n == 4);
    for (int i = 0; i < n && i < 4; i++) if (strcmp(e[i].id, ids[i])) { fprintf(stderr, "FAIL manage %d: %s\n", i, e[i].id); fails++; }
    if (n == 4) {
        CHECK(!strcmp(e[0].name, "Mine") && !e[0].locked && !e[0].hidden);
        CHECK(e[1].locked && e[3].locked && !strcmp(e[3].name, "Pinned"));
        CHECK(e[2].hidden && e[2].unfinished && !e[2].locked);
    }
    // locked entries: no hide, no remove; a missing pin list locks everything
    CHECK(mg_hide(&c, "pinned", 1, err, sizeof err) && strstr(err, "Locked") && !exists(dir, "os/pinned/hs-hidden"));
    CHECK(mg_remove(&c, "Shell", err, sizeof err) && exists(dir, "os/Shell/autorun.sh"));
    MgCard nopins; mg_open(&nopins, dir, "/no/such/pins");
    CHECK(!nopins.pins_ok && mg_locked(&nopins, "My OS") && mg_remove(&nopins, "My OS", err, sizeof err));
    // bad ids are refused before anything is touched
    const char *bad[] = {"", ".", "..", "../autorun", "os/x", "a/b", "stock", "Sd-Access", "hs-manage", ".hidden"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) CHECK(mg_remove(&c, bad[i], err, sizeof err));
    CHECK(mg_remove(&c, "link", err, sizeof err) && exists(card, "autorun/os/My OS/autorun.sh"));
    // hide / show; an unfinished install cannot be shown
    CHECK(!mg_hide(&c, "My OS", 1, err, sizeof err) && has_text(dir, "os/My OS/hs-hidden", ""));
    Entry me[MAX_ENTRIES]; int mn = entries_load(dir, me, MAX_ENTRIES);
    CHECK(entry_find(me, mn, "My OS") < 0);
    CHECK(!mg_hide(&c, "My OS", 0, err, sizeof err) && !exists(dir, "os/My OS/hs-hidden"));
    CHECK(mg_hide(&c, "half", 0, err, sizeof err) && exists(dir, "os/half/hs-hidden"));
    // the menu lists Manage only for boot.sh (HSBOOT_MANAGE), after the OSes, and never starts it by itself
    CHECK(entry_find(me, mn, ID_MANAGE) < 0);
    setenv("HSBOOT_MANAGE", "1", 1);
    mn = entries_load(dir, me, MAX_ENTRIES);
    int mi = entry_find(me, mn, ID_MANAGE);
    CHECK(mi == mn - 2 && !me[mi].start[0]);
    BootState bs = {0}; int fb; snprintf(bs.last, sizeof bs.last, "%s", ID_MANAGE);
    CHECK(boot_default(me, mn, &bs, &fb) == mn - 1);
    char empty[700]; snprintf(empty, sizeof empty, "%s/mg-empty", tmp); mkdir(empty, 0755); mk(empty, "os");
    CHECK(entries_load(empty, me, MAX_ENTRIES) == 1);                                 // nothing to manage: Stock only
    unsetenv("HSBOOT_MANAGE");

    // restore: a backup of "My OS" as installOs leaves it (replaced, added, files)
    mk(card, "hs-rollback"); mk(card, "hs-rollback/os"); mk(card, "hs-rollback/os/My OS");
    mk(card, "hs-rollback/os/My OS/files"); mk(card, "hs-rollback/os/My OS/files/lib");
    putf(card, "hs-rollback/os/My OS/files/autorun.sh", "old start\n");
    putf(card, "hs-rollback/os/My OS/files/lib/caf\xC3\xA9 1.so", "old lib\n");
    putf(dir, "os/My OS/autorun.sh", "new start\n");
    putf(dir, "os/My OS/new.txt", "added\n");
    putf(dir, "os/My OS/hs-installed.json", "{}");
    putf(dir, "os/My OS/keep.txt", "untouched\n");
    putf(card, "hs-rollback/os/My OS/manifest.json",
         "{\"files\":[\"autorun.sh\",\"lib/caf\\u00e9 1.so\",\"keep.txt\"],\"replaced\":[\"autorun.sh\",\"lib/caf\\u00e9 1.so\"],"
         "\"added\":[\"new.txt\",\"gone.txt\"]}");
    mg_list(&c, e, MG_MAX); CHECK(e[0].restorable && !e[1].restorable);
    // refused, nothing changed: a manifest path out of the folder, then a backup file that is missing
    putf(card, "hs-rollback/os/My OS/manifest.json.good", "");
    snprintf(p, sizeof p, "%s/hs-rollback/os/My OS/manifest.json", card);
    char good[400]; FILE *f = fopen(p, "r"); size_t gl = fread(good, 1, sizeof good - 1, f); fclose(f); good[gl] = 0;
    put(p, "{\"replaced\":[\"../../x\"],\"added\":[]}");
    CHECK(mg_restore(&c, "My OS", err, sizeof err) && strstr(err, "bad path") && has_text(dir, "os/My OS/autorun.sh", "new start\n"));
    put(p, "{\"replaced\":[\"missing.sh\"],\"added\":[\"new.txt\"]}");
    CHECK(mg_restore(&c, "My OS", err, sizeof err) && strstr(err, "incomplete") && exists(dir, "os/My OS/new.txt"));
    put(p, "{\"replaced\":[\"a\"]}");
    CHECK(mg_restore(&c, "My OS", err, sizeof err) && strstr(err, "unreadable"));
    put(p, good);
    putf(dir, "os/My OS/hs-hidden", "");                                              // the user's own hide survives
    CHECK(!mg_restore(&c, "My OS", err, sizeof err));
    CHECK(has_text(dir, "os/My OS/autorun.sh", "old start\n") && has_text(dir, "os/My OS/lib/caf\xC3\xA9 1.so", "old lib\n"));
    CHECK(!exists(dir, "os/My OS/new.txt") && !exists(dir, "os/My OS/hs-installed.json") && has_text(dir, "os/My OS/keep.txt", "untouched\n"));
    CHECK(has_text(dir, "os/My OS/hs-hidden", "") && !exists(card, "hs-rollback/os/My OS") && exists(card, "hs-rollback/os"));
    CHECK(mg_restore(&c, "My OS", err, sizeof err) && strstr(err, "No previous"));
    // remove: the folder and its backup; nothing outside them (a link inside is removed, its target kept)
    mk(card, "hs-rollback/os/My OS"); putf(card, "hs-rollback/os/My OS/manifest.json", "{}");
    mk(card, "hs-rollback/os/other"); putf(card, "hs-rollback/os/other/manifest.json", "{}");
    putf(card, "outside.txt", "keep\n");
    snprintf(p, sizeof p, "%s/os/My OS/lib/out", dir); if (symlink(card, p)) {}
    CHECK(!mg_remove(&c, "My OS", err, sizeof err));
    CHECK(!exists(dir, "os/My OS") && !exists(card, "hs-rollback/os/My OS") && exists(card, "hs-rollback/os/other/manifest.json"));
    CHECK(has_text(card, "outside.txt", "keep\n") && exists(dir, "os/half/autorun.sh") && exists(dir, "os/pinned/s.sh"));
    CHECK(mg_remove(&c, "My OS", err, sizeof err) && strstr(err, "gone"));
    CHECK(!mg_remove(&c, "half", err, sizeof err) && !exists(dir, "os/half"));       // an unfinished install can be removed
    // a 1.4 card: os/ and hs-rollback/ both at the root
    snprintf(p, sizeof p, "%s/fw14", tmp); mkdir(p, 0755);
    CHECK(!mg_open(&c, p, pins) && !strcmp(c.card, p));
    // rel paths
    CHECK(mg_rel_ok("a/b c.txt") && !mg_rel_ok("/a") && !mg_rel_ok("a//b") && !mg_rel_ok("a/./b") && !mg_rel_ok("a/..") && !mg_rel_ok("a\\b"));
}

static void check_input(void) {
    int sel = 0;
#define IN(a, b, c) menu_input((const unsigned char[3]){a, b, c}, 2, &sel)
    CHECK(IN(0xB0, 100, 0) == 0 && sel == 0);            // a zero step is not a turn
    CHECK(IN(0x99, 37, 11) == 0 && sel == 0);            // a pad brush is not a hit
    CHECK(IN(0xB0, 16, 90) == 0);                        // knob position report
    CHECK(IN(0xB0, 100, 1) == 1 && sel == 1);
    CHECK(IN(0xB0, 100, 127) == 1 && sel == 0);
    CHECK(IN(0x99, 36, 100) == 1 && sel == 1);           // pad 2
    CHECK(IN(0x99, 42, 100) == 0 && sel == 1);           // pad 3: no third entry
    CHECK(IN(0x90, 111, 0) == 0 && IN(0x90, 111, 127) == 2);
#undef IN
}

int main(void) {
    const char *t = getenv("TMPDIR");
    char root[512]; snprintf(root, sizeof root, "%s/hsboot-check-XXXXXX", t && *t ? t : "/tmp");
    if (!mkdtemp(root)) { perror("mkdtemp"); return 1; }
    check_json();
    check_input();
    check_entries(root);
    check_state(root);
    check_hs_os_card(root);
    check_dsb_boot(root);
    check_manage(root);
    char cmd[600]; snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
    if (system(cmd)) {}
    if (fails) { fprintf(stderr, "check_menu: %d failed\n", fails); return 1; }
    puts("check_menu ok");
    return 0;
}
