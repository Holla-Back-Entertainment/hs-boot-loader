#!/bin/sh
# hs-menukey.so checks (run inside the hs-flavor-tools image from the repo root): builds the shim, then feeds
# panel bytes through a fake panel node and checks back.sh runs only for SHIFT + STOP held the whole time.
set -e
T=$(mktemp -d)
gcc -O2 -Wall -Wextra -Werror -shared -fPIC -o out/hs-menukey.so src/boot/hs-menukey.c -ldl -lpthread
cat > "$T/app.c" <<'C'
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
int main(int c, char **v) {   // app <file> <chunk>: open the "panel", read it in chunks, then idle 400 ms
    (void)c; if (getenv("PIDF")) { FILE *p = fopen(getenv("PIDF"), "w"); fprintf(p, "%d", (int)getpid()); fclose(p); }
    int fd = open(v[1], O_RDONLY); char b[4096]; int n = atoi(v[2]);
    int outfd = open(v[1], O_WRONLY);  // stock opens the LED output after its button input
    if (outfd < 0) return 2;
    while (read(fd, b, n) > 0) usleep(1000);
    usleep(400000); close(outfd); close(fd); return 0;
}
C
gcc -O2 -o "$T/app" "$T/app.c"
cat > "$T/mk.c" <<'C'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c, char **v) {   // mk <hex> [framed]: bytes to stdout, framed = 3 bytes per 32-byte frame
    unsigned char d[256]; int n = 0; for (char *p = v[1]; p[0] && p[1]; ) { if (*p == ' ') { p++; continue; }
        char h[3] = {p[0], p[1], 0}; d[n++] = (unsigned char)strtol(h, 0, 16); p += 2; }
    if (c < 3) { fwrite(d, 1, n, stdout); return 0; }
    for (int i = 0; i < n; i += 3) { unsigned char f[32] = {0}; int l = n - i < 3 ? n - i : 3;
        f[1] = (unsigned char)l; memcpy(f + 16, d + i, l); fwrite(f, 1, 32, stdout); }
    return 0;
}
C
gcc -O2 -o "$T/mk" "$T/mk.c"
printf '#!/bin/sh\nprintf %%s "$1" > %s/fired\n' "$T" > "$T/back.sh"
FAIL=0
run() {    # <name> <expect 1|0> <hex bytes> [framed]
    rm -f "$T/fired" "$T/panel"
    "$T/mk" "$3" $4 > "$T/panel"
    env ${4:+HSMK_FRAMED=1} HSMK_DEV="$T/panel" HSMK_BACK="$T/back.sh" HSMK_HOLD_MS=200 \
        LD_PRELOAD="$PWD/out/hs-menukey.so" "$T/app" "$T/panel" "${5:-3}"
    sleep 0.2
    got=0; [ -e "$T/fired" ] && got=1
    if [ "$got" = "$2" ]; then echo "ok   $1"; else echo "FAIL $1 (fired=$got)"; FAIL=1; fi
}
run "SHIFT+STOP held"                    1 "90317f 90517f"
run "STOP then SHIFT held"               1 "90517f 90317f"
run "running status"                     1 "90317f 517f"
run "split reads (1 byte)"               1 "90317f 90517f" "" 1
run "STOP released early (note off)"     0 "90317f 90517f 805100"
run "SHIFT released early (vel 0)"       0 "90317f 90517f 903100"
run "SHIFT alone"                        0 "90317f"
run "other buttons"                      0 "90327f 90527f"
run "realtime bytes in between"          1 "90 f8 31 7f fe 90 51 7f"
run "framed (stock app mode)"            1 "90317f 90517f" framed 64
run "framed, released"                   0 "90317f 90517f 805100" framed 96
rm -f "$T/fired"; "$T/mk" 90317f90517f > "$T/panel"
PIDF="$T/pid" HSMK_DEV="$T/panel" HSMK_BACK="$T/back.sh" HSMK_HOLD_MS=200 LD_PRELOAD="$PWD/out/hs-menukey.so" "$T/app" "$T/panel" 3
sleep 0.2; if [ "$(cat "$T/fired")" = "$(cat "$T/pid")" ]; then echo "ok   back.sh gets the app's pid"; else echo "FAIL pid"; FAIL=1; fi
# not the panel: the same bytes on another file do nothing
rm -f "$T/fired"; "$T/mk" 90317f90517f > "$T/other"
HSMK_DEV="$T/panel" HSMK_BACK="$T/back.sh" HSMK_HOLD_MS=200 LD_PRELOAD="$PWD/out/hs-menukey.so" "$T/app" "$T/other" 3
sleep 0.2; if [ -e "$T/fired" ]; then echo "FAIL other file fired"; FAIL=1; else echo "ok   other file ignored"; fi
# no back.sh (a card without the menu): nothing runs, the app is unaffected
rm -f "$T/fired"; "$T/mk" 90317f90517f > "$T/panel"
HSMK_DEV="$T/panel" HSMK_BACK="$T/none.sh" HSMK_HOLD_MS=200 LD_PRELOAD="$PWD/out/hs-menukey.so" "$T/app" "$T/panel" 3
echo "ok   no back.sh: app ran normally"
LD_PRELOAD="$PWD/out/hs-menukey.so" /bin/true && echo "ok   loads into an unrelated process"
sh -n src/boot/back.sh && sh -n src/boot/boot.sh && echo "ok   script syntax"
rm -rf "$T"
exit $FAIL
