#!/bin/sh
# roll_history keeps only the last HISTN boots: run the real function from boot.sh on a temp card dir.
set -e
T=$(mktemp -d); DIR=$T HISTN=3
eval "$(sed -n '/^roll_history() {/,/^}/p' "$(dirname "$0")/../src/boot/boot.sh")"
for i in 1 2 3 4 5; do
    printf '== boot n%s ==\nline %s\n' "$i" "$i" > "$T/last-boot.log"
    roll_history
done
n=$(grep -c '^== boot ' "$T/boot-history.log")
[ "$n" = 3 ] && grep -q 'n3' "$T/boot-history.log" && ! grep -q 'n2' "$T/boot-history.log" || { echo "FAIL history ($n boots)"; exit 1; }
rm -rf "$T"; echo "check-history ok"
