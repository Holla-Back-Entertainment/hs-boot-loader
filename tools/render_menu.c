// Draws the menu and splash screens with the loader's own drawing code, no hardware: out/menu-*.ppm.
// aarch64 Linux: sh tools/render_menu.sh
#include "../src/boot/bootdraw.h"

static void shot(const char *name) {
    char p[96];
    snprintf(p, sizeof p, "out/%s.ppm", name);
    FILE *f = fopen(p, "wb");
    if (!f) { perror(p); _exit(1); }
    fprintf(f, "P6\n320 240\n255\n");
    for (int y = 0; y < 240; y++)
        for (int x = 0; x < 320; x++) {
            unsigned char c[3] = {screen[y][x] >> 16, screen[y][x] >> 8, screen[y][x]};
            fwrite(c, 1, 3, f);
        }
    fclose(f);
}

int main(void) {
    static Entry e[MAX_ENTRIES];
    int n = entries_load("out/empty-card", e, MAX_ENTRIES);          // no OS added: Stock only
    boot_draw(e, n, 0, 0, 0, 0, -1, 0); shot("menu-stock-only");
    n = entries_load("out/demo-card", e, MAX_ENTRIES);               // two example folders + Stock
    boot_draw(e, n, 0, 0, 5, 0, -1, 0); shot("menu-countdown");
    boot_draw(e, n, 1, 0, 0, 0, -1, 0); shot("menu-pick");
    boot_draw(e, n, n - 1, 1, 0, 0, -1, 0); shot("menu-crash-fallback");
    boot_draw(e, n, 0, 0, 5, 0, 2, 0); shot("menu-carousel-record");
    boot_draw(e, n, 1, 0, 0, 0, 15, 0); shot("menu-carousel-card");
    boot_draw(e, n, 1, 0, 0, 0, 15, 53); shot("menu-carousel-transition");
    boot_splash(e[0].name, "Loading"); shot("splash-loading");
    return 0;
}
