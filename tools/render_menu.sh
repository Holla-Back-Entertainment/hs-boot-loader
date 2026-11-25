#!/bin/sh
# Render the loader's screens into out/*.ppm (aarch64 Linux). Example entries only.
set -e
cd "$(dirname "$0")/.."
mkdir -p out/empty-card/os "out/demo-card/os/My OS" "out/demo-card/os/Second OS"
for n in "My OS" "Second OS"; do
    printf '{ "name": "%s", "version": "1.0", "start": "start.sh" }\n' "$n" > "out/demo-card/os/$n/os.json"
    : > "out/demo-card/os/$n/start.sh"
done
${CC:-gcc} -O2 -Wall -Isrc/display -o out/render_menu tools/render_menu.c src/boot/menu.c src/display/screen.c
./out/render_menu
