// HS Boot Manage: hide, show, remove and restore the card's os/<id>/ folders from the Sample itself.
// No hardware here (hsboot.c draws it, check_menu.c tests it). The rules match the HS Boot updater
// (updater/card.js and updater/os.js), so a card handled by either one reads the same to the other:
//   - hs-hidden in an OS folder hides it from the menu. Content "hs-updater" (or "hs-updater user") = an
//     install or restore that did not finish: it stays hidden until it is finished, removed or restored.
//   - an entry pinned by the card's autorun.sh (os/<id>/... or boot/<id>.sh) is locked: never changed here.
//   - Restore puts back what hs-rollback/os/<id>/manifest.json says the last update replaced (restoreOs).
// Only os/<id>/ and <card>/hs-rollback/os/<id>/ are ever written or deleted. Every path below the
// autorun folder is opened one part at a time without following symlinks.
#ifndef HS_BOOT_MANAGE_H
#define HS_BOOT_MANAGE_H
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "menu.h"

#define MG static __attribute__((unused))
#define MG_MARK "hs-updater"                  // hs-hidden content while a write is unfinished (card.js MARK)
#define MG_META "hs-installed.json"           // card.js META
#define MG_MAX 64
#define MG_PINS 32768

typedef struct {
    char id[64], name[40], version[32];
    int hidden, unfinished, locked, restorable;
} MgEntry;

typedef struct {
    char dir[512];                            // the autorun folder: os/ lives here (card root on 1.4, autorun/ on 1.3)
    char card[512];                           // the card root: hs-rollback/ lives here
    char pins[MG_PINS];                       // pinned paths, lower case, one per line
    int pins_ok;                              // 0 = the pin list could not be read: every entry is locked
} MgCard;

// ---------- names and paths ----------
static const char *const MG_RESERVED[] = {ID_STOCK, ID_SD_ACCESS, ID_HSAKAI, ID_HSFX, ID_MANAGE};

// A folder name Manage may touch: what menu.c's good_folder() accepts, reserved names in any case refused,
// no slash, not "." or "..". 0 = refused.
MG int mg_id_ok(const char *id) {
    size_t n = strlen(id);
    if (!n || n >= 64 || id[0] == '.' || strchr(id, '/') || strchr(id, '\\') || strchr(id, '=')) return 0;
    for (const char *c = id; *c; c++) if ((unsigned char)*c < 0x20 || *c == 0x7F) return 0;
    for (size_t i = 0; i < sizeof MG_RESERVED / sizeof *MG_RESERVED; i++) if (!strcasecmp(id, MG_RESERVED[i])) return 0;
    return 1;
}

// A path inside a folder, as a manifest names it: relative, no "", "." or ".." part, no backslash or control byte.
MG int mg_rel_ok(const char *rel) {
    size_t n = strlen(rel);
    if (!n || n >= 1024 || rel[0] == '/' || strchr(rel, '\\')) return 0;
    for (const char *c = rel; *c; c++) if ((unsigned char)*c < 0x20 || *c == 0x7F) return 0;
    for (const char *p = rel; ; ) {
        const char *e = strchr(p, '/');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (!len || (len == 1 && p[0] == '.') || (len == 2 && p[0] == '.' && p[1] == '.')) return 0;
        if (!e) return 1;
        p = e + 1;
    }
}

// ---------- pins: "<sha256>  <path>" lines, as autorun.sh hands them to boot.sh ----------
MG void mg_pins_parse(MgCard *c, const char *text) {
    size_t at = 0;
    c->pins[0] = 0;
    for (const char *l = text; l && *l; ) {
        const char *e = strchr(l, '\n');
        size_t len = e ? (size_t)(e - l) : strlen(l);
        size_t h = 0;
        while (h < len && isxdigit((unsigned char)l[h])) h++;
        if (h == 64 && len > 66 && l[64] == ' ' && (l[65] == ' ' || l[65] == '*')) {
            const char *p = l + 66, *q = l + len;
            while (p < q && *p == ' ') p++;
            while (q > p && (q[-1] == ' ' || q[-1] == '\r' || q[-1] == '\t')) q--;
            if (q - p >= 2 && p[0] == '.' && p[1] == '/') p += 2;
            if (q > p && at + (size_t)(q - p) + 2 < sizeof c->pins) {
                for (; p < q; p++) c->pins[at++] = (char)tolower((unsigned char)*p);
                c->pins[at++] = '\n';
                c->pins[at] = 0;
            }
        }
        l = e ? e + 1 : NULL;
    }
}

// card.js isPinned(): a pinned path under os/<id>/ or boot/<id>.sh, in any case. Unknown pins lock everything.
MG int mg_locked(const MgCard *c, const char *id) {
    if (!c->pins_ok) return 1;
    char low[64], a[80], b[80];
    size_t i = 0;
    for (; id[i] && i < sizeof low - 1; i++) low[i] = (char)tolower((unsigned char)id[i]);
    low[i] = 0;
    int an = snprintf(a, sizeof a, "os/%s/", low), bn = snprintf(b, sizeof b, "boot/%s.sh", low);
    for (const char *l = c->pins; *l; ) {
        const char *e = strchr(l, '\n');
        size_t len = e ? (size_t)(e - l) : strlen(l);
        if ((len >= (size_t)an && !strncmp(l, a, (size_t)an)) || (len == (size_t)bn && !strncmp(l, b, (size_t)bn))) return 1;
        if (!e) break;
        l = e + 1;
    }
    return 0;
}

// The card root: the parent of a 1.3 "autorun" folder (when the parent has no launcher of its own), else dir.
MG int mg_open(MgCard *c, const char *dir, const char *pins_file) {
    memset(c, 0, sizeof *c);
    if ((size_t)snprintf(c->dir, sizeof c->dir, "%s", dir) >= sizeof c->dir) return -1;
    size_t n = strlen(c->dir);
    while (n > 1 && c->dir[n - 1] == '/') c->dir[--n] = 0;
    snprintf(c->card, sizeof c->card, "%s", c->dir);
    char *slash = strrchr(c->card, '/');
    if (slash && !strcasecmp(slash + 1, "autorun")) {
        char top[600];
        *slash = 0;
        if (!c->card[0]) snprintf(c->card, sizeof c->card, "/");
        snprintf(top, sizeof top, "%s/autorun.sh", c->card);
        if (!access(top, F_OK)) snprintf(c->card, sizeof c->card, "%s", c->dir);   // a launcher above: dir is the root
    }
    FILE *f = pins_file ? fopen(pins_file, "r") : NULL;
    if (f) {
        static char text[MG_PINS];
        size_t got = fread(text, 1, sizeof text - 1, f);
        c->pins_ok = !ferror(f) && feof(f);                          // a cut list could miss a pin: lock all
        fclose(f);
        text[got] = 0;
        mg_pins_parse(c, text);
    }
    return 0;
}

// ---------- safe file access: one part at a time, never through a symlink ----------
static int mg_sub(int at, const char *name, int create) {         // a directory below `at`
    int fd = openat(at, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0 && errno == ENOENT && create && !mkdirat(at, name, 0755))
        fd = openat(at, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    return fd;
}

// Opens the folder holding rel's last part (made on the way when create) and points *leaf at that part.
static int mg_parent(int at, const char *rel, int create, const char **leaf) {
    char part[1024];
    int fd = dup(at);
    const char *p = rel;
    for (const char *e; fd >= 0 && (e = strchr(p, '/')); p = e + 1) {
        snprintf(part, sizeof part, "%.*s", (int)(e - p), p);
        int next = mg_sub(fd, part, create);
        close(fd);
        fd = next;
    }
    *leaf = p;
    return fd;
}

static int mg_root(const char *path) { return open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC); }

static int mg_osdir(const MgCard *c) {                             // <dir>/os
    int d = mg_root(c->dir);
    if (d < 0) return -1;
    int os = mg_sub(d, "os", 0);
    close(d);
    return os;
}

static int mg_backdir(const MgCard *c, const char *id) {           // <card>/hs-rollback/os/<id>, or -1
    int fd = mg_root(c->card);
    const char *parts[] = {"hs-rollback", "os", id};
    for (int i = 0; i < 3 && fd >= 0; i++) { int next = mg_sub(fd, parts[i], 0); close(fd); fd = next; }
    return fd;
}

// Reads a regular file (not a link) of at most cap - 1 bytes. Returns its length, -1 if missing or not a file.
static long mg_read(int at, const char *name, char *buf, size_t cap) {
    int fd = openat(at, name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return -1;
    struct stat st;
    long n = -1;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && (size_t)st.st_size < cap) {
        size_t got = 0;
        ssize_t r;
        while (got < cap - 1 && (r = read(fd, buf + got, cap - 1 - got)) > 0) got += (size_t)r;
        buf[got] = 0;
        n = (long)got;
    }
    close(fd);
    return n;
}

static int mg_write(int at, const char *name, const char *text) {   // replace a file's bytes, then fsync
    int fd = openat(at, name, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
    if (fd < 0) return -1;
    size_t n = strlen(text);
    int bad = n && write(fd, text, n) != (ssize_t)n;
    if (fsync(fd)) bad = 1;
    if (close(fd)) bad = 1;
    return bad ? -1 : 0;
}

static int mg_unlink(int at, const char *name) {                   // a file or link; a missing one is fine
    return unlinkat(at, name, 0) && errno != ENOENT ? -1 : 0;
}

// Deletes `name` below `at` and everything in it. Links are removed, never followed. 0 = gone.
static int mg_rmtree(int at, const char *name, int depth) {
    struct stat st;
    if (fstatat(at, name, &st, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
    if (!S_ISDIR(st.st_mode)) return unlinkat(at, name, 0) && errno != ENOENT ? -1 : 0;
    if (depth > 32) return -1;
    int fd = openat(at, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return -1;
    DIR *d = fdopendir(fd);
    if (!d) { close(fd); return -1; }
    int bad = 0;
    for (int pass = 0; pass < 64; pass++) {                        // re-read until empty: deleting while reading may skip names
        int seen = 0;
        rewinddir(d);
        for (struct dirent *de; (de = readdir(d)); ) {
            if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
            seen = 1;
            if (mg_rmtree(dirfd(d), de->d_name, depth + 1)) { bad = 1; break; }
        }
        if (!seen || bad) break;
    }
    closedir(d);
    if (bad || unlinkat(at, name, AT_REMOVEDIR)) return -1;
    return 0;
}

// ---------- the list ----------
static int mg_cmp(const void *a, const void *b) { return strcmp(((const MgEntry *)a)->id, ((const MgEntry *)b)->id); }

static void mg_fill(const MgCard *c, int os, MgEntry *e) {
    char path[700], buf[4096], start[256];
    snprintf(path, sizeof path, "%s/os/%s", c->dir, e->id);
    int kind = label_name(path, e->id, e->name, sizeof e->name, e->version, sizeof e->version);
    int fd = mg_sub(os, e->id, 0);
    if (fd >= 0) {
        if (!kind && mg_read(fd, "os.json", buf, sizeof buf) >= 0) {   // the name on the menu, as entries_load gives it
            char nm[sizeof e->name], v[sizeof e->version];
            if (!osjson_parse(buf, nm, sizeof nm, v, sizeof v, start, sizeof start)) {
                snprintf(e->name, sizeof e->name, "%s", nm);
                snprintf(e->version, sizeof e->version, "%s", v);
            }
        }
        struct stat st;
        e->hidden = !fstatat(fd, "hs-hidden", &st, AT_SYMLINK_NOFOLLOW);
        e->unfinished = e->hidden && mg_read(fd, "hs-hidden", buf, sizeof buf) >= 0 && !strncmp(buf, MG_MARK, strlen(MG_MARK));
        close(fd);
    }
    e->locked = mg_locked(c, e->id);
    int back = mg_backdir(c, e->id);
    if (back >= 0) {
        struct stat st;
        e->restorable = !fstatat(back, "manifest.json", &st, AT_SYMLINK_NOFOLLOW) && S_ISREG(st.st_mode);
        close(back);
    }
}

// Every OS folder in os/, hidden ones too, sorted by folder name. Links and reserved names are left out.
MG int mg_list(const MgCard *c, MgEntry *e, int max) {
    int os = mg_osdir(c);
    if (os < 0) return 0;
    int scan = dup(os);
    DIR *d = scan < 0 ? NULL : fdopendir(scan);
    if (!d) { if (scan >= 0) close(scan); close(os); return 0; }
    int n = 0;
    for (struct dirent *de; n < max && (de = readdir(d)); ) {
        struct stat st;
        if (!mg_id_ok(de->d_name) || fstatat(os, de->d_name, &st, AT_SYMLINK_NOFOLLOW) || !S_ISDIR(st.st_mode)) continue;
        memset(&e[n], 0, sizeof *e);
        snprintf(e[n].id, sizeof e[n].id, "%.63s", de->d_name);   // mg_id_ok: under 64
        n++;
    }
    closedir(d);
    qsort(e, (size_t)n, sizeof *e, mg_cmp);
    for (int i = 0; i < n; i++) mg_fill(c, os, &e[i]);
    close(os);
    return n;
}

// ---------- actions: 0 = done; -1 = refused or failed, *err says why in a line that fits the screen ----------
#define MG_FAIL(...) do { snprintf(err, en, __VA_ARGS__); goto out; } while (0)

// The entry's folder, after every check that applies to all actions.
static int mg_target(const MgCard *c, const char *id, int *os, char *err, size_t en) {
    *os = -1;
    if (!mg_id_ok(id)) { snprintf(err, en, "Not an OS folder name"); return -1; }
    if (mg_locked(c, id)) { snprintf(err, en, "Locked by this card's launcher"); return -1; }
    if ((*os = mg_osdir(c)) < 0) { snprintf(err, en, "No os folder on this card"); return -1; }
    int fd = mg_sub(*os, id, 0);
    if (fd < 0) { snprintf(err, en, "%s", errno == ENOENT ? "That OS folder is gone" : "Not a plain folder"); close(*os); *os = -1; }
    return fd;
}

MG int mg_hide(const MgCard *c, const char *id, int hide, char *err, size_t en) {
    int os, rc = -1, fd = mg_target(c, id, &os, err, en);
    if (fd < 0) return -1;
    char buf[256];
    struct stat st;
    int has = !fstatat(fd, "hs-hidden", &st, AT_SYMLINK_NOFOLLOW);
    if (has && !S_ISREG(st.st_mode)) MG_FAIL("hs-hidden is not a file");
    if (has && mg_read(fd, "hs-hidden", buf, sizeof buf) >= 0 && !strncmp(buf, MG_MARK, strlen(MG_MARK)))
        MG_FAIL("Unfinished install: remove or restore it");
    if (hide && !has && mg_write(fd, "hs-hidden", "")) MG_FAIL("Could not write to the card");
    if (!hide && has && mg_unlink(fd, "hs-hidden")) MG_FAIL("Could not write to the card");
    rc = 0;
out:
    close(fd); close(os);
    return rc;
}

// Removes os/<id>/ and hs-rollback/os/<id>/. hs-hidden goes in first and comes off last, so a remove cut short
// leaves a hidden folder that Manage lists and can remove again.
MG int mg_remove(const MgCard *c, const char *id, char *err, size_t en) {
    int os, rc = -1, fd = mg_target(c, id, &os, err, en);
    if (fd < 0) return -1;
    struct stat st;
    if (fstatat(fd, "hs-hidden", &st, AT_SYMLINK_NOFOLLOW) && mg_write(fd, "hs-hidden", "")) MG_FAIL("Could not write to the card");
    DIR *d = fdopendir(fd);
    if (!d) MG_FAIL("Could not read the folder");
    fd = -1;                                                       // owned by d now
    int bad = 0;
    for (int pass = 0; pass < 64; pass++) {
        int seen = 0;
        rewinddir(d);
        for (struct dirent *de; (de = readdir(d)); ) {
            if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..") || !strcmp(de->d_name, "hs-hidden")) continue;
            seen = 1;
            if (mg_rmtree(dirfd(d), de->d_name, 0)) { bad = 1; break; }
        }
        if (!seen || bad) break;
    }
    if (!bad && mg_unlink(dirfd(d), "hs-hidden")) bad = 1;
    closedir(d);
    if (bad || unlinkat(os, id, AT_REMOVEDIR)) MG_FAIL("Could not delete every file");
    int back = mg_root(c->card), r = back < 0 ? -1 : mg_sub(back, "hs-rollback", 0), o = r < 0 ? -1 : mg_sub(r, "os", 0);
    int left = o >= 0 && mg_rmtree(o, id, 0);
    if (back >= 0) close(back);
    if (r >= 0) close(r);
    if (o >= 0) close(o);
    if (left) MG_FAIL("Removed. Its backup could not be deleted");
    rc = 0;
out:
    if (fd >= 0) close(fd);
    close(os);
    return rc;
}

// ---------- manifest.json: {"files": [...], "replaced": [...], "added": [...]} (os.js installOs) ----------
typedef struct { char **v; int n, cap; } MgList;

static const char *mj_ws(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; return p; }

static char *mj_utf8(char *o, unsigned u) {
    if (u < 0x80) *o++ = (char)u;
    else if (u < 0x800) { *o++ = (char)(0xC0 | u >> 6); *o++ = (char)(0x80 | (u & 63)); }
    else if (u < 0x10000) { *o++ = (char)(0xE0 | u >> 12); *o++ = (char)(0x80 | (u >> 6 & 63)); *o++ = (char)(0x80 | (u & 63)); }
    else { *o++ = (char)(0xF0 | u >> 18); *o++ = (char)(0x80 | (u >> 12 & 63)); *o++ = (char)(0x80 | (u >> 6 & 63)); *o++ = (char)(0x80 | (u & 63)); }
    return o;
}

static int mj_hex4(const char *p, unsigned *u) {
    *u = 0;
    for (int i = 0; i < 4; i++) {
        char h = p[i];
        *u <<= 4;
        if (h >= '0' && h <= '9') *u |= (unsigned)(h - '0');
        else if ((h | 32) >= 'a' && (h | 32) <= 'f') *u |= (unsigned)((h | 32) - 'a' + 10);
        else return -1;
    }
    return 0;
}

// A JSON string at p into *o (UTF-8, NUL-ended; o has room: a string never grows when decoded). NULL if malformed.
static const char *mj_str(const char *p, char **o) {
    if (*p++ != '"') return NULL;
    char *w = o ? *o : NULL;
    for (; *p != '"'; p++) {
        unsigned u = (unsigned char)*p;
        if (!u || u < 0x20) return NULL;
        if (u == '\\') {
            switch (*++p) {
            case '"': u = '"'; break; case '\\': u = '\\'; break; case '/': u = '/'; break;
            case 'b': u = '\b'; break; case 'f': u = '\f'; break; case 'n': u = '\n'; break;
            case 'r': u = '\r'; break; case 't': u = '\t'; break;
            case 'u': {
                if (mj_hex4(p + 1, &u)) return NULL;
                p += 4;
                if (u >= 0xD800 && u < 0xDC00) {                 // a surrogate pair
                    unsigned lo;
                    if (p[1] != '\\' || p[2] != 'u' || mj_hex4(p + 3, &lo) || lo < 0xDC00 || lo > 0xDFFF) return NULL;
                    u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                    p += 6;
                } else if (u >= 0xDC00 && u < 0xE000) return NULL;
                if (!u) return NULL;                              // a NUL would cut the path short
                if (w) w = mj_utf8(w, u);
                continue;
            }
            default: return NULL;
            }
        }
        if (w) *w++ = (char)u;
    }
    if (w) { *w++ = 0; *o = w; }
    return p + 1;
}

static const char *mj_skip(const char *p, int depth) {
    p = mj_ws(p);
    if (*p == '"') return mj_str(p, NULL);
    if (*p == '{' || *p == '[') {
        char close = *p == '{' ? '}' : ']';
        if (depth > 32) return NULL;
        p = mj_ws(p + 1);
        if (*p == close) return p + 1;
        for (;;) {
            if (close == '}') {
                if (!(p = mj_str(mj_ws(p), NULL))) return NULL;
                p = mj_ws(p);
                if (*p++ != ':') return NULL;
            }
            if (!(p = mj_skip(p, depth + 1))) return NULL;
            p = mj_ws(p);
            if (*p == ',') { p++; continue; }
            return *p == close ? p + 1 : NULL;
        }
    }
    const char *s = p;
    while (*p && (isalnum((unsigned char)*p) || *p == '-' || *p == '+' || *p == '.')) p++;
    return p > s ? p : NULL;
}

static int mg_push(MgList *l, char *s) {
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 64;
        char **v = realloc(l->v, (size_t)cap * sizeof *v);
        if (!v) return -1;
        l->v = v; l->cap = cap;
    }
    l->v[l->n++] = s;
    return 0;
}

// Fills replaced and added (strings in out, which must be as big as text). Both arrays are required. 0 = read.
MG int mg_manifest(const char *text, char *out, MgList *replaced, MgList *added) {
    int got = 0;
    const char *p = mj_ws(text);
    if (*p++ != '{') return -1;
    p = mj_ws(p);
    if (*p == '}') return -1;
    for (;;) {
        char key[1024], *k = key;
        const char *ks = mj_ws(p), *ke = mj_str(ks, NULL);       // a decoded key is never longer than its JSON
        if (!ke || ke - ks > (long)sizeof key) return -1;
        mj_str(ks, &k);
        p = mj_ws(ke);
        if (*p++ != ':') return -1;
        p = mj_ws(p);
        MgList *l = !strcmp(key, "replaced") ? replaced : !strcmp(key, "added") ? added : NULL;
        if (l) {
            if (*p++ != '[') return -1;
            l->n = 0;
            p = mj_ws(p);
            if (*p == ']') p++;
            else for (;;) {
                char *s = out;
                if (!(p = mj_str(mj_ws(p), &out)) || mg_push(l, s)) return -1;
                p = mj_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p++ != ']') return -1;
                break;
            }
            got |= l == replaced ? 1 : 2;
        } else if (!(p = mj_skip(p, 0))) return -1;
        p = mj_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p != '}') return -1;
        break;
    }
    return got == 3 ? 0 : -1;
}

// Copies at:src to to:dst (made with its folders). 0 = copied and synced.
static int mg_copy(int from, const char *src, int to, const char *dst) {
    const char *sl, *dl;
    int sp = mg_parent(from, src, 0, &sl), dp = sp < 0 ? -1 : mg_parent(to, dst, 1, &dl);
    int in = dp < 0 ? -1 : openat(sp, sl, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    int out = in < 0 ? -1 : openat(dp, dl, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
    int bad = out < 0;
    char buf[65536];
    for (ssize_t r; !bad && (r = read(in, buf, sizeof buf)) != 0; ) {
        if (r < 0) { bad = 1; break; }
        for (ssize_t w = 0, k; w < r; w += k) if ((k = write(out, buf + w, (size_t)(r - w))) <= 0) { bad = 1; break; }
    }
    if (out >= 0) { if (fsync(out)) bad = 1; if (close(out)) bad = 1; }
    if (in >= 0) close(in);
    if (dp >= 0) close(dp);
    if (sp >= 0) close(sp);
    return bad ? -1 : 0;
}

static int mg_is_file(int at, const char *rel) {
    const char *leaf;
    int fd = mg_parent(at, rel, 0, &leaf);
    if (fd < 0) return 0;
    struct stat st;
    int ok = !fstatat(fd, leaf, &st, AT_SYMLINK_NOFOLLOW) && S_ISREG(st.st_mode);
    close(fd);
    return ok;
}

// os.js restoreOs(): puts back what the last update replaced, takes off what it added and its hs-installed.json,
// then deletes the backup. Files the update did not touch stay. hs-hidden holds "hs-updater" meanwhile (the menu
// skips the folder), so a restore cut short is listed as unfinished and can be run again: the backup goes last.
MG int mg_restore(const MgCard *c, const char *id, char *err, size_t en) {
    int os, rc = -1, back = -1, fd = mg_target(c, id, &os, err, en);
    if (fd < 0) return -1;
    char *text = NULL, *strs = NULL, marker[256];
    MgList rep = {0}, add = {0};
    int files = -1;
    if ((back = mg_backdir(c, id)) < 0) MG_FAIL("No previous version to restore");
    struct stat st;
    if (fstatat(back, "manifest.json", &st, AT_SYMLINK_NOFOLLOW) || !S_ISREG(st.st_mode)) MG_FAIL("No previous version to restore");
    if (st.st_size > 1024 * 1024 || !(text = malloc((size_t)st.st_size + 1)) || !(strs = malloc((size_t)st.st_size + 1)))
        MG_FAIL("The backup list is too big");
    if (mg_read(back, "manifest.json", text, (size_t)st.st_size + 1) < 0 || mg_manifest(text, strs, &rep, &add))
        MG_FAIL("The backup list is unreadable. No change");
    for (int i = 0; i < rep.n; i++) if (!mg_rel_ok(rep.v[i])) MG_FAIL("The backup list has a bad path. No change");
    for (int i = 0; i < add.n; i++) if (!mg_rel_ok(add.v[i])) MG_FAIL("The backup list has a bad path. No change");
    if ((files = mg_sub(back, "files", 0)) < 0 && rep.n) MG_FAIL("The backup is incomplete. No change");
    for (int i = 0; i < rep.n; i++) if (!mg_is_file(files, rep.v[i])) MG_FAIL("The backup is incomplete. No change");
    long m = mg_read(fd, "hs-hidden", marker, sizeof marker);
    int user_hidden = m >= 0 && strcmp(marker, MG_MARK);           // a user's own hide survives the restore
    if (mg_write(fd, "hs-hidden", user_hidden ? MG_MARK " user" : MG_MARK)) MG_FAIL("Could not write to the card");
    for (int i = 0; i <= add.n; i++) {                             // os.js ignores files it cannot remove here
        const char *rel = i < add.n ? add.v[i] : MG_META, *leaf;
        if (!strcasecmp(rel, "hs-hidden")) continue;
        int dfd = mg_parent(fd, rel, 0, &leaf);
        if (dfd >= 0) { if (mg_unlink(dfd, leaf)) fprintf(stderr, "hsboot manage: %s: %s not removed\n", id, rel); close(dfd); }
    }
    for (int i = 0; i < rep.n; i++)
        if (strcasecmp(rep.v[i], "hs-hidden") && mg_copy(files, rep.v[i], fd, rep.v[i])) MG_FAIL("Restore stopped part way: try again");
    if (user_hidden ? mg_write(fd, "hs-hidden", "") : mg_unlink(fd, "hs-hidden")) MG_FAIL("Could not write to the card");
    close(back); back = -1;
    int r = mg_root(c->card), rb = r < 0 ? -1 : mg_sub(r, "hs-rollback", 0), ro = rb < 0 ? -1 : mg_sub(rb, "os", 0);
    int left = ro < 0 || mg_rmtree(ro, id, 0);
    if (r >= 0) close(r);
    if (rb >= 0) close(rb);
    if (ro >= 0) close(ro);
    if (left) MG_FAIL("Restored. The old backup is still there");
    rc = 0;
out:
    free(text); free(strs); free(rep.v); free(add.v);
    if (files >= 0) close(files);
    if (back >= 0) close(back);
    close(fd); close(os);
    return rc;
}
#undef MG_FAIL
#endif
