#!/bin/sh
# Build the loader (aarch64 Linux, native or cross: CC=aarch64-linux-gnu-gcc) and run the checks with `sh build.sh check`.
set -e
cd "$(dirname "$0")"
CC=${CC:-gcc}
F="-O2 -Wall -Wextra -Werror"
mkdir -p out
$CC $F -Isrc/display -o out/hsboot src/boot/hsboot.c src/boot/menu.c src/display/screen.c
$CC $F -shared -fPIC -o out/hs-menukey.so src/boot/hs-menukey.c -ldl -lpthread
$CC $F -Isrc/display -o out/hsrecords src/records/hsrecords.c src/boot/menu.c src/display/screen.c -lm
echo "built out/hsboot out/hs-menukey.so out/hsrecords"
[ "$1" = check ] || exit 0
$CC $F -o out/check_menu src/boot/check_menu.c src/boot/menu.c && ./out/check_menu > out/check_menu.log 2>&1 && echo "check_menu ok"
$CC $F -Isrc/display -Wl,--wrap=open,--wrap=ioctl -o out/check-drm tests/check-fw14-drm.c src/display/screen.c && ./out/check-drm > out/check-drm.log 2>&1 && echo "check-drm ok"
sh tests/check-menukey.sh > out/check-menukey.log 2>&1 && echo "check-menukey ok"
sh tests/check-history.sh > out/check-history.log 2>&1 && cat out/check-history.log
timeout 150 sh src/boot/check-hs-os.sh > out/check-hs-os.log 2>&1 && echo "check-hs-os ok"
