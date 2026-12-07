// HS Boot logic: os.json, entry list, boot state. No hardware here (see menu.h).
#include "menu.h"
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// ---------- os.json: a small reader for one flat object of string fields ----------
static const char *ws(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; return p; }

// Reads a JSON string at p (on the opening quote) into out (truncated to on-1). Returns the
// byte after the closing quote, or NULL. \uXXXX outside ASCII becomes '?' (the font is ASCII).
static const char *read_str(const char *p, char *out, size_t on) {
    if (*p != '"') return NULL;
    size_t n = 0;
    for (p++; *p != '"'; p++) {
        char c = *p;
        if (!c || (unsigned char)c < 0x20) return NULL;
        if (c == '\\') {
            c = *++p;
            switch (c) {
            case '"': case '\\': case '/': break;
            case 'n': case 't': case 'r': case 'b': case 'f': c = ' '; break;
            case 'u': {
                unsigned v = 0;
                for (int i = 0; i < 4; i++) {
                    char h = *++p; v <<= 4;
                    if (h >= '0' && h <= '9') v |= (unsigned)(h - '0');
                    else if ((h | 32) >= 'a' && (h | 32) <= 'f') v |= (unsigned)((h | 32) - 'a' + 10);
                    else return NULL;
                }
                c = v >= 32 && v < 127 ? (char)v : '?';
                break;
            }
            default: return NULL;
            }
        }
        if (out && n + 1 < on) out[n++] = c;
    }
    if (out && on) out[n] = 0;
    return p + 1;
}

// Skips any JSON value (string, number, literal, nested object/array). Returns NULL if malformed.
static const char *skip_value(const char *p) {
    if (*p == '"') return read_str(p, NULL, 0);
    int depth = 0;
    for (; *p; p++) {
        if (*p == '"') { if (!(p = read_str(p, NULL, 0))) return NULL; p--; continue; }
        if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') { if (!depth) return p; depth--; if (!depth) return p + 1; }
        else if (*p == ',' && !depth) return p;
    }
    return depth ? NULL : p;
}

int osjson_parse(const char *json, char *name, size_t nn, char *version, size_t vn, char *start, size_t sn) {
    name[0] = version[0] = start[0] = 0;
    const char *p = ws(json);
    if (*p++ != '{') return -1;
    p = ws(p);
    if (*p == '}') return -1;
    for (;;) {
        char key[32];
        if (!(p = read_str(ws(p), key, sizeof key))) return -1;
        p = ws(p);
        if (*p++ != ':') return -1;
        p = ws(p);
        char *dst = !strcmp(key, "name") ? name : !strcmp(key, "version") ? version : !strcmp(key, "start") ? start : NULL;
        size_t dn = dst == name ? nn : dst == version ? vn : sn;
        if (dst && *p == '"') {
            char tmp[1024];
            if (!(p = read_str(p, tmp, sizeof tmp))) return -1;
            if (dst == start && strlen(tmp) >= sn) return -1;          // a cut path would point elsewhere
            snprintf(dst, dn, "%s", tmp);
        } else if (dst) return -1;                                     // known keys must be strings
        else if (!(p = skip_value(p))) return -1;
        p = ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == '}') break;
        return -1;
    }
    if (!name[0] || !start[0]) return -1;
    if (start[0] == '/' || strstr(start, "..")) return -1;           // stays inside its own folder
    return 0;
}

// ---------- entries ----------
static int cmp_names(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

const char *kind_name(int kind) { return kind == KIND_NATIVE ? "native" : kind == KIND_AUTORUN ? "autorun" : "builtin"; }

static int is_file(const char *p) { struct stat st; return !stat(p, &st) && S_ISREG(st.st_mode); }

// One line of a small text file: CR/LF cut, a UTF-8 BOM dropped, control bytes become '?', spaces trimmed.
// Lines past the first `want` are not read. Returns how many lines were read (0 if no file).
static int read_lines(const char *path, char *l1, size_t n1, char *l2, size_t n2) {
    l1[0] = 0; if (l2) l2[0] = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char buf[512]; int got = 0;
    for (int i = 0; i < 2 && fgets(buf, sizeof buf, f); i++) {
        char *s = buf;
        if (!i && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) s += 3;
        s[strcspn(s, "\r\n")] = 0;
        for (char *c = s; *c; c++) if ((unsigned char)*c < 0x20 || *c == 0x7F || (unsigned char)*c >= 0x80) *c = '?';
        while (*s == ' ') s++;
        size_t len = strlen(s); while (len && s[len - 1] == ' ') s[--len] = 0;
        if (!i) snprintf(l1, n1, "%s", s); else if (l2) snprintf(l2, n2, "%s", s);
        got++;
        if (!l2) break;
    }
    fclose(f);
    return got;
}

int label_name(const char *dir, const char *folder, char *name, size_t nn, char *sub, size_t sn) {
    char p[700];
    snprintf(p, sizeof p, "%s/dsb-record.txt", dir);
    if (read_lines(p, name, nn, sub, sn) && name[0]) return 1;
    if (sub) sub[0] = 0;
    snprintf(p, sizeof p, "%s/sampleboot.txt", dir);
    if (read_lines(p, name, nn, NULL, 0) && name[0]) return 2;
    snprintf(name, nn, "%s", folder);
    for (char *c = name; *c; c++) if ((unsigned char)*c < 0x20 || (unsigned char)*c >= 0x7F) *c = '?';
    return 0;
}

// Mirrors SampleBoot's entry_script() (MIT, Paxi / pxcm; see boot/NOTICE.txt): every "path" value in
// autorun.json, in order, the first that names a file in the folder; else autorun.sh.
int autorun_script(const char *dir, char *out, size_t on) {
    char p[1200];
    snprintf(p, sizeof p, "%s/autorun.json", dir);
    FILE *f = fopen(p, "rb");
    if (f) {
        static char js[65536];
        size_t n = fread(js, 1, sizeof js - 1, f);
        fclose(f);
        js[n] = 0;
        for (char *q = js; (q = strstr(q, "\"path\"")); ) {
            q = (char *)ws(q + 6);
            if (*q != ':') continue;
            q = (char *)ws(q + 1);
            if (*q != '"') continue;
            char *e = strchr(++q, '"');
            if (!e) break;
            size_t len = (size_t)(e - q);
            if (len && len < on && len < 256 && *q != '/') {
                char name[256];
                snprintf(name, sizeof name, "%.*s", (int)len, q);
                snprintf(p, sizeof p, "%s/%s", dir, name);
                if (!strstr(name, "..") && !strchr(name, '\\') && is_file(p)) { snprintf(out, on, "%s", name); return 0; }
            }
            q = e + 1;
        }
    }
    snprintf(p, sizeof p, "%s/autorun.sh", dir);
    if (is_file(p) && on > 10) { snprintf(out, on, "autorun.sh"); return 0; }
    return -1;
}

static int load_folder(const char *osdir, const char *folder, Entry *e) {
    char path[700];
    snprintf(e->id, sizeof e->id, "%s", folder);
    if ((size_t)snprintf(e->dir, sizeof e->dir, "%s/%s", osdir, folder) >= sizeof e->dir) {
        fprintf(stderr, "hsboot: %s: path too long\n", folder); return -1;
    }
    char start[256];
    snprintf(path, sizeof path, "%s/os.json", e->dir);
    FILE *f = fopen(path, "r");
    if (f) {                                                          // HS Boot native: os.json + its start script
        char buf[4096]; size_t n = fread(buf, 1, sizeof buf - 1, f);
        int big = !feof(f);
        fclose(f);
        buf[n] = 0;
        if (big || osjson_parse(buf, e->name, sizeof e->name, e->version, sizeof e->version, start, sizeof start)) {
            fprintf(stderr, "hsboot: %s: bad os.json\n", folder); return -1;
        }
        e->kind = KIND_NATIVE;
        char nm[sizeof e->name], sub[sizeof e->version];             // dsb-record.txt, when there, names it on the menu
        if (label_name(e->dir, folder, nm, sizeof nm, sub, sizeof sub) == 1) {
            snprintf(e->name, sizeof e->name, "%s", nm);
            if (sub[0]) snprintf(e->version, sizeof e->version, "%s", sub);
        }
    } else {                                                          // an OS's unchanged release autorun folder
        if (autorun_script(e->dir, start, sizeof start)) { fprintf(stderr, "hsboot: %s: no os.json, autorun.json or autorun.sh\n", folder); return -1; }
        e->kind = KIND_AUTORUN;
        label_name(e->dir, folder, e->name, sizeof e->name, e->version, sizeof e->version);
    }
    if ((size_t)snprintf(e->start, sizeof e->start, "%s/%s", e->dir, start) >= sizeof e->start || access(e->start, R_OK)) {
        fprintf(stderr, "hsboot: %s: start script %s missing\n", folder, start); return -1;
    }
    if ((size_t)snprintf(e->art, sizeof e->art, "%s/dsb-record.png", e->dir) >= sizeof e->art || !is_file(e->art)) e->art[0] = 0;
    return 0;
}

static int builtin(const char *autorun_dir, Entry *e, const char *id, const char *name) {
    memset(e, 0, sizeof *e);
    snprintf(e->id, sizeof e->id, "%s", id);
    snprintf(e->name, sizeof e->name, "%s", name);
    e->kind = KIND_BUILTIN;
    if ((size_t)snprintf(e->art, sizeof e->art, "%s/boot/art/%s.png", autorun_dir, id) >= sizeof e->art || !is_file(e->art)) e->art[0] = 0;
    if (!strcmp(id, ID_STOCK)) return 1;
    snprintf(e->start, sizeof e->start, "%s/boot/%s.sh", autorun_dir, id);
    return !access(e->start, R_OK);                                   // only on a card that ships it
}

// a folder name that can be an id: fits, no control bytes (it is written to the state file, one per line)
static int good_folder(const char *s) {
    if (!s[0] || s[0] == '.' || strlen(s) >= sizeof ((Entry *)0)->id) return 0;
    if (!strcmp(s, ID_HSAKAI) || !strcmp(s, ID_HSFX) || !strcmp(s, ID_SD_ACCESS) || !strcmp(s, ID_STOCK) || !strcmp(s, ID_MANAGE)) return 0;
    for (; *s; s++) if ((unsigned char)*s < 0x20 || *s == 0x7F || *s == '=') return 0;
    return 1;
}

int entries_load(const char *autorun_dir, Entry *e, int max) {
    if (max < 2) return 0;
    int n = 0;
    n += builtin(autorun_dir, &e[n], ID_HSAKAI, "HS AKAI");          // the HS OS / D.S.B Boot cards have no HS AKAI
    if (n < max - 1) n += builtin(autorun_dir, &e[n], ID_HSFX, "HS FX");

    char osdir[512]; snprintf(osdir, sizeof osdir, "%s/os", autorun_dir);
    DIR *d = opendir(osdir);
    enum { SCAN = 256 };
    char *names[SCAN]; int nn = 0, folders = 0;
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) && nn < SCAN) {
            if (!good_folder(de->d_name)) continue;
            char p[800]; struct stat st;
            snprintf(p, sizeof p, "%s/%s", osdir, de->d_name);
            if (stat(p, &st) || !S_ISDIR(st.st_mode)) continue;
            folders++;                                                // hidden ones too: Manage can show them again
            char hp[900]; snprintf(hp, sizeof hp, "%s/hs-hidden", p);   // an empty file "hs-hidden" in the folder hides it without deleting it
            if (access(hp, F_OK) == 0) continue;
            if (!(names[nn] = strdup(de->d_name))) break;
            nn++;
        }
        closedir(d);
    }
    qsort(names, (size_t)nn, sizeof *names, cmp_names);
    for (int i = 0; i < nn; i++) {
        if (n < max - 1) {
            memset(&e[n], 0, sizeof *e);
            if (!load_folder(osdir, names[i], &e[n])) n++;
        } else fprintf(stderr, "hsboot: %s: menu full\n", names[i]);
        free(names[i]);
    }
    const char *mg = getenv("HSBOOT_MANAGE");                      // only boot.sh runs Manage (not the integrated D.S.B session)
    if (folders && mg && mg[0] && n < max - 2) {                    // never take Update's slot
        builtin(autorun_dir, &e[n], ID_MANAGE, "Manage");
        e[n].start[0] = 0;                                            // hsboot manage, not a script
        snprintf(e[n++].version, sizeof e->version, "Hide, remove, restore");
    }
    if (n < max - 1) n += builtin(autorun_dir, &e[n], ID_SD_ACCESS, "Update");
    builtin(autorun_dir, &e[n++], ID_STOCK, "Stock");
    return n;
}

int entry_find(const Entry *e, int n, const char *id) {
    for (int i = 0; i < n; i++) if (!strcmp(e[i].id, id)) return i;
    return -1;
}

// ---------- boot state: "key=value" lines on the card ----------
void state_load(const char *path, BootState *s) {
    memset(s, 0, sizeof *s);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *v = strchr(line, '=');
        if (!v) continue;
        *v++ = 0;
        if (!strcmp(line, "last")) snprintf(s->last, sizeof s->last, "%s", v);
        else if (!strcmp(line, "pending")) snprintf(s->pending, sizeof s->pending, "%s", v);
        else if (!strcmp(line, "crashes")) { long c = strtol(v, NULL, 10); s->crashes = c < 0 ? 0 : c > 99 ? 99 : (int)c; }
    }
    fclose(f);
}

int state_save(const char *path, const BootState *s) {
    char tmp[600]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { perror(tmp); return -1; }
    char buf[256];
    int n = snprintf(buf, sizeof buf, "last=%s\npending=%s\ncrashes=%d\n", s->last, s->pending, s->crashes);
    int bad = write(fd, buf, (size_t)n) != n || fsync(fd);
    if (close(fd)) bad = 1;
    if (bad || rename(tmp, path)) { perror(path); unlink(tmp); return -1; }
    return 0;
}

void state_started(BootState *s, const char *id) {
    snprintf(s->last, sizeof s->last, "%s", id);
    if (!strcmp(id, ID_STOCK)) { s->pending[0] = 0; s->crashes = 0; return; }   // stock is systemd's job
    if (!strcmp(s->pending, id)) { if (s->crashes < 99) s->crashes++; }
    else { snprintf(s->pending, sizeof s->pending, "%s", id); s->crashes = 1; }
}

void state_ok(BootState *s, const char *id) {
    if (!strcmp(s->pending, id)) { s->pending[0] = 0; s->crashes = 0; }
}

int boot_default(const Entry *e, int n, const BootState *s, int *fallback) {
    *fallback = 0;
    if (s->pending[0] && s->crashes >= 2) { *fallback = 1; int i = entry_find(e, n, ID_STOCK); return i < 0 ? n - 1 : i; }
    int i = s->last[0] ? entry_find(e, n, s->last) : -1;
    if (i < 0) i = 0;
    return !strcmp(e[i].id, ID_SD_ACCESS) || !strcmp(e[i].id, ID_MANAGE) ? n - 1 : i;   // never auto-start a tool
}

int menu_input(const unsigned char m[3], int n, int *sel) {
    static const unsigned char pad[16] = {37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53};  // pad 1 = bottom-left
    int st = m[0] & 0xF0, ch = m[0] & 0x0F, on = st == 0x90 && m[2];
    if (st == 0xB0 && ch == 0 && m[1] == 100) {                      // data encoder, relative
        int d = m[2] < 64 ? m[2] : m[2] - 128;
        if (!d || n < 1) return 0;
        *sel = (*sel + (d > 0 ? 1 : -1) + n) % n;
        return 1;
    }
    if (on && ch == 0 && m[1] == 111) return 2;                      // encoder push
    if (on && ch == 9 && m[2] >= 12)
        for (int p = 0; p < 16 && p < n; p++) if (pad[p] == m[1]) { *sel = p; return 1; }
    return 0;
}
