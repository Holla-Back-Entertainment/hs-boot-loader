// HS Boot logic with no hardware: os.json parsing, the entry list, and the boot state
// (last choice + crash count). Tested by check_menu.c on the build host.
#ifndef HS_BOOT_MENU_H
#define HS_BOOT_MENU_H
#include <stddef.h>

#define MAX_ENTRIES 40                       // built-ins + up to 37 folders + Stock (D.S.B Boot: 32+ third-party OSes)
#define ID_HSAKAI "hs-akai"
#define ID_HSFX "hs-fx"
#define ID_SD_ACCESS "sd-access"
#define ID_STOCK "stock"
#define ID_MANAGE "hs-manage"                // Manage (boot.sh sets HSBOOT_MANAGE=1 to list it); never a folder name

enum { KIND_BUILTIN, KIND_NATIVE, KIND_AUTORUN };   // boot/<id>.sh | os/<f>/os.json | os/<f>/autorun.json (an OS's release folder)

typedef struct {
    char id[64];                             // folder name; "hs-akai", "hs-fx" and "stock" are the built-ins
    char name[40], version[32];              // version = the small sub-line (os.json version, or dsb-record.txt line 2)
    char start[512];                         // absolute path of the start script ("" for Stock)
    char dir[512];                           // the entry's folder ("" for built-ins)
    char art[600];                           // label art: <dir>/dsb-record.png or <autorun>/boot/art/<id>.png, "" if none
    int kind;
} Entry;

typedef struct {
    char last[64];                           // last entry started
    char pending[64];                        // entry whose start is not yet confirmed healthy
    int crashes;                             // unconfirmed starts of `pending` in a row
} BootState;

// os.json: {"name": "...", "version": "...", "start": "start.sh"}. Unknown keys are ignored.
// Returns 0 on success; name and start are required, start must be a relative path without "..".
int osjson_parse(const char *json, char *name, size_t nn, char *version, size_t vn, char *start, size_t sn);

// The start script of an OS's release autorun folder, as the firmware (and SampleBoot) pick it: the first
// "path" in its autorun.json that names a file in the folder (relative, no ".."), else autorun.sh.
// Writes it relative to dir. Returns 0 when found.
int autorun_script(const char *dir, char *out, size_t on);

// The name on the menu for a folder: dsb-record.txt line 1 (line 2, if any, into sub), else sampleboot.txt
// line 1, else the folder name. Returns 1 when dsb-record.txt gave it, 2 sampleboot.txt, 0 the folder name.
int label_name(const char *dir, const char *folder, char *name, size_t nn, char *sub, size_t sn);

// HS AKAI (card has boot/hs-akai.sh), HS FX (boot/hs-fx.sh), then <autorun>/os/<folder>/ entries sorted
// by folder name (os.json = native, else autorun.json / autorun.sh = an unchanged OS release), then Manage
// (only when HSBOOT_MANAGE is set and os/ has a folder) and Update (boot/sd-access.sh), Stock last.
// Folders with a bad os.json or no start script are skipped (reason on stderr).
int entries_load(const char *autorun_dir, Entry *e, int max);
int entry_find(const Entry *e, int n, const char *id);
const char *kind_name(int kind);

void state_load(const char *path, BootState *s);
int state_save(const char *path, const BootState *s);    // write tmp, fsync, rename
void state_started(BootState *s, const char *id);        // an entry is about to start
void state_ok(BootState *s, const char *id);             // it ran long enough: not a crash

// Entry to start after the timeout. *fallback = 1 when the last entry crashed twice in a row.
int boot_default(const Entry *e, int n, const BootState *s, int *fallback);
// One panel message (note or CC) on the menu. Returns 0 = ignore, 1 = the user moved (*sel updated, stop the
// countdown), 2 = start *sel. A zero encoder step and a pad brush under velocity 12 are not the user.
int menu_input(const unsigned char m[3], int n, int *sel);

#endif
