#!/bin/sh
# Dry run of the HS OS card's boot path, in the build container (build.sh): the real boot.sh,
# hs-os.sh and hsboot (HSBOOT_HEADLESS picks the default), with a stand-in hsos and systemctl.
# Checks: a clean exit (SHIFT+STOP, exit 102) returns to the menu, which then WAITS (HSBOOT_NOAUTO) and does not
# start stock or count a crash; a crash starts stock and counts; two crashes in a row make Stock the default. Uses /tmp/hs-boot, /tmp/hs-os and /run/hs-boot: never run on the device.
set -e
SRC=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
OUT="$SRC/../../out"
T=$(mktemp -d)
A="$T/HS OS/autorun"                                # a mount point with a space, like the real card
mkdir -p "$A/os/hs-os" "$T/bin" /tmp/hs-boot /run/hs-boot
cp "$SRC/boot.sh" "$OUT/hsboot" /tmp/hs-boot/
cp "$SRC/../../examples/entry-os.sh" "$A/os/hs-os/start.sh"
printf "#!/bin/sh\nexit 0\n" > "$A/os/hs-os/hs-import"
: > "$A/os/hs-os/hs-base.so"
echo '{"name": "D.S.B", "version": "M0", "start": "start.sh"}' > "$A/os/hs-os/os.json"
printf '#!/bin/sh\necho "$*" >> "%s/systemctl.log"\n' "$T" > "$T/bin/systemctl"
printf '#!/bin/sh\nexit 1\n' > "$T/bin/killall"
chmod 755 "$T/bin/systemctl" "$T/bin/killall"
echo stock-app > "$T/stock"; FW=$(sha256sum "$T/stock" | cut -d' ' -f1)
mkdir -p "$A/boot"
cp "$SRC/back.sh" "$OUT/hs-menukey.so" "$A/boot/"
CHECKSUM=$(command -v sha256sum)
cat > "$T/bin/sha256sum" <<EOF
#!/bin/sh
if [ "\$1" = "$T/stock" ]; then
    echo hash-stock >> "$T/order"
fi
exec "$CHECKSUM" "\$@"
EOF
chmod 755 "$T/bin/sha256sum"
pins() { (cd "$A" && sha256sum boot/back.sh boot/hs-menukey.so os/hs-os/os.json os/hs-os/start.sh os/hs-os/hsos os/hs-os/hs-import os/hs-os/hs-base.so) > /tmp/hs-boot/pins; }

boot() {    # $1 = what the stand-in hsos does; prints "<starts of stock> <state file on one line>"
    printf '#!/bin/sh\necho "$HSOS_ROOT/HS-OS/pads" > "%s/pads"\n%s\n' "$T" "$1" > "$A/os/hs-os/hsos"
    : > "$T/systemctl.log"; [ -n "$KEEP_PINS" ] || pins
    PATH="$T/bin:$PATH" HSBOOT_HEADLESS=1 HSBOOT_STOCK_BIN="$T/stock" sh /tmp/hs-boot/boot.sh "$A" "${2-$FW}" > "$T/boot.log" 2>&1
    echo "$(grep -c '^start ac50.service' "$T/systemctl.log") $(tr '\n' ' ' < "$A/hs-boot.state")"
}
want() { [ "$1" = "$2" ] || { echo "check-hs-os FAIL: got '$1', want '$2'"; cat "$T/boot.log"; exit 1; }; }

# the real hsboot behind a wrapper that logs whether boot.sh asked the menu to wait
mv /tmp/hs-boot/hsboot /tmp/hs-boot/hsboot.real
cat > /tmp/hs-boot/hsboot <<EOF
#!/bin/sh
if [ "\$1" = pick ]; then
    echo "pick noauto=[\$HSBOOT_NOAUTO]" >> "$T/picks"
    grep -qsx pick "$T/order" || {
        test ! -e /tmp/hs-boot/hs-menukey.so || exit 1
        echo pick >> "$T/order"
    }
fi
exec /tmp/hs-boot/hsboot.real "\$@"
EOF
chmod 755 /tmp/hs-boot/hsboot
# SHIFT+STOP (exit 0 -> 102): back to the menu (waiting), nothing counted, stock not started; then the run after it crashes
want "$(boot 'if [ -e "'$T'/ran" ]; then kill -9 $$; fi; : > "'$T'/ran"; exit 0')" "1 last=hs-os pending=hs-os crashes=1 "
want "$(tr '\n' ' ' < "$T/picks")" "pick noauto=[] pick noauto=[1] "          # first pick auto-starts, the one after SHIFT+STOP waits
grep -q 'exited to the menu' "$T/boot.log" || { echo "check-hs-os FAIL: no menu return"; cat "$T/boot.log"; exit 1; }
want "$(sort "$T/order" | tr '\n' ' ')" "hash-stock pick "   # hashed once, behind the menu: either may be first
test -f /tmp/hs-boot/hs-menukey.so
want "$(cat "$T/pads")" "$T/HS OS/HS-OS/pads"                               # pads folder on this card
want "$(boot 'exit 1')" "1 last=hs-os pending=hs-os crashes=2 "             # a second crash in a row
/tmp/hs-boot/hsboot list "$A" "$A/hs-boot.state" | grep -q '^\* stock' || { echo "check-hs-os FAIL: no fallback"; exit 1; }
want "$(boot 'exit 0')" "1 last=stock pending= crashes=0 "                  # the default is now Stock
rm -f "$A/hs-boot.state" "$T/pads"
want "$(boot 'exit 0' 0000)" "1 last=hs-os pending=hs-os crashes=1 "         # other firmware: stock, OS never runs
grep -q 'not a tested firmware' "$T/boot.log" && [ ! -e "$T/pads" ] || { echo "check-hs-os FAIL: firmware gate"; exit 1; }
rm -f "$A/hs-boot.state" "$T/pads"
want "$(boot 'exit 1' "0000 $FW 1111")" "1 last=hs-os pending=hs-os crashes=1 "   # several firmwares listed, ours among them: the OS runs
[ -e "$T/pads" ] || { echo "check-hs-os FAIL: firmware list"; exit 1; }
rm "$A/hs-boot.state"; pins; echo "# tampered" >> "$A/os/hs-os/start.sh"
KEEP_PINS=1; want "$(boot 'exit 0')" "1 last=hs-os pending=hs-os crashes=1 " # a changed OS file: stock
grep -q 'do not match their pins' "$T/boot.log" || { echo "check-hs-os FAIL: pin gate"; exit 1; }
# power key (hsos exit 3): start.sh powers off and the shutdown kills boot.sh, so the session must be marked healthy first
cp "$SRC/../../examples/entry-os.sh" "$A/os/hs-os/start.sh"; KEEP_PINS=; rm -f "$A/hs-boot.state"
printf '#!/bin/sh\n: > "%s/off"\n' "$T" > "$T/bin/poweroff"; printf '#!/bin/sh\n' > "$T/bin/sync"
printf '#!/bin/sh\necho "$*" >> "%s/systemctl.log"\n[ "$1" = is-system-running ] && [ -e "%s/off" ] && echo stopping\nexit 0\n' "$T" "$T" > "$T/bin/systemctl"
chmod 755 "$T/bin/poweroff" "$T/bin/sync" "$T/bin/systemctl"
want "$(boot 'exit 3')" "0 last=hs-os pending= crashes=0 "
# Update (sd-access): the USB loan returns 0. A changed or removed autorun.sh means a new loader was copied on:
# "Update installed" and stock (the old pins are in RAM). An unchanged one goes back to the menu, which waits.
rm -f "$T/off" "$A/hs-boot.state" "$T/picks"
echo old > "$A/autorun.sh"
printf 'case "$(cat "%s/sd-mode")" in change) echo new >> "$1/autorun.sh" ;; remove) rm -f "$1/autorun.sh" ;; esac\nexit 0\n' "$T" > "$A/boot/sd-access.sh"
pins() { (cd "$A" && sha256sum boot/back.sh boot/hs-menukey.so boot/sd-access.sh os/hs-os/os.json os/hs-os/start.sh os/hs-os/hsos os/hs-os/hs-import os/hs-os/hs-base.so) > /tmp/hs-boot/pins; }
cat > /tmp/hs-boot/hsboot <<EOF
#!/bin/sh
if [ "\$1" = pick ]; then
    echo "pick noauto=[\$HSBOOT_NOAUTO]" >> "$T/picks"
    [ -e "$T/sd-picked" ] || { : > "$T/sd-picked"; printf 'sd-access\n%s\n\nbuiltin\n' "$A/boot/sd-access.sh"; exit 0; }
fi
[ "\$1" = notice ] && echo "notice \$2 / \$3" >> "$T/picks"
exec /tmp/hs-boot/hsboot.real "\$@"
EOF
echo keep > "$T/sd-mode"; rm -f "$T/sd-picked"
want "$(boot 'exit 1')" "1 last=hs-os pending=hs-os crashes=1 "             # unchanged: menu (waiting), then the OS
want "$(tr '\n' '|' < "$T/picks")" "pick noauto=[]|pick noauto=[1]|"
for mode in change remove; do
    echo "$mode" > "$T/sd-mode"; rm -f "$T/sd-picked" "$T/picks" "$T/pads"; echo old > "$A/autorun.sh"
    r=$(HSBOOT_UPDATE_WAIT=0 boot 'exit 1'); want "${r%% *}" 1                # stock; the OS never runs
    want "$(tr '\n' '|' < "$T/picks")" "pick noauto=[]|notice Update installed / Restart to finish|"
    grep -q 'update installed: restart to finish' "$T/boot.log" && [ ! -e "$T/pads" ] ||
        { echo "check-hs-os FAIL: update restart ($mode)"; cat "$T/boot.log"; exit 1; }
done
# Manage: boot.sh asks the menu for it (HSBOOT_MANAGE=1), runs "hsboot manage" with the card's pins and returns to
# the menu, which waits; a failed Manage also returns to the menu (Stock stays reachable), never to stock directly.
rm -f "$A/hs-boot.state" "$T/picks" "$T/pads"; pins
cat > /tmp/hs-boot/hsboot <<EOF
#!/bin/sh
if [ "\$1" = pick ]; then
    echo "pick noauto=[\$HSBOOT_NOAUTO] manage=[\$HSBOOT_MANAGE]" >> "$T/picks"
    [ -e "$T/mg-picked" ] || { : > "$T/mg-picked"; printf 'hs-manage\n\n\nbuiltin\n'; exit 0; }
fi
[ "\$1" = manage ] && { echo "manage \$2 \$3" >> "$T/picks"; exit "\$(cat "$T/mg-rc")"; }
exec /tmp/hs-boot/hsboot.real "\$@"
EOF
for rc in 0 2; do
    echo "$rc" > "$T/mg-rc"; rm -f "$T/mg-picked" "$T/picks" "$A/hs-boot.state"
    want "$(boot 'exit 1')" "1 last=hs-os pending=hs-os crashes=1 "             # menu (waiting) after Manage, then the OS
    want "$(tr '\n' '|' < "$T/picks")" "pick noauto=[] manage=[1]|manage $A /tmp/hs-boot/pins|pick noauto=[1] manage=[1]|"
done
# the real hsboot on this card: Manage is listed, the pinned hs-os is locked; a dropped-in folder with spaces is
# hidden, shown and removed with its backup, and nothing else on the card changes
HSBOOT_MANAGE=1 /tmp/hs-boot/hsboot.real list "$A" "$A/hs-boot.state" | grep -q ' hs-manage ' || { echo "check-hs-os FAIL: no Manage entry"; exit 1; }
want "$(/tmp/hs-boot/hsboot.real manage-list "$A" /tmp/hs-boot/pins)" "hs-os|D.S.B|locked "
/tmp/hs-boot/hsboot.real manage-do "$A" /tmp/hs-boot/pins remove hs-os 2>/dev/null && { echo "check-hs-os FAIL: removed a pinned OS"; exit 1; }
mkdir -p "$A/os/Drop In OS/sub" "$A/../hs-rollback/os/Drop In OS";   # 1.3 card: hs-rollback/ at the card root
 echo x > "$A/os/Drop In OS/autorun.sh"; echo y > "$A/os/Drop In OS/sub/f"
/tmp/hs-boot/hsboot.real manage-do "$A" /tmp/hs-boot/pins hide "Drop In OS" && [ -e "$A/os/Drop In OS/hs-hidden" ] ||
    { echo "check-hs-os FAIL: hide"; exit 1; }
/tmp/hs-boot/hsboot.real manage-do "$A" /tmp/hs-boot/pins show "Drop In OS" && [ ! -e "$A/os/Drop In OS/hs-hidden" ] ||
    { echo "check-hs-os FAIL: show"; exit 1; }
/tmp/hs-boot/hsboot.real manage-do "$A" /tmp/hs-boot/pins remove "Drop In OS" && [ ! -e "$A/os/Drop In OS" ] &&
    [ ! -e "$A/../hs-rollback/os/Drop In OS" ] && [ -d "$A/../hs-rollback/os" ] && [ -f "$A/os/hs-os/start.sh" ] || { echo "check-hs-os FAIL: remove"; exit 1; }
(cd "$A" && sha256sum -c /tmp/hs-boot/pins >/dev/null) || { echo "check-hs-os FAIL: Manage changed a pinned file"; exit 1; }
# autorun.sh.in: stock is killed first, and a failed boot-file pin starts it again (never a dead screen)
mkdir -p "$T/ar/boot"; echo x > "$T/ar/boot/boot.sh"; echo x > "$T/ar/boot/hsboot"
sed 's#@PINS@#0000  boot/boot.sh\n0000  boot/hsboot#' "$SRC/autorun.sh.in" > "$T/ar/autorun.sh"
printf '#!/bin/sh\necho 0\n' > "$T/bin/id"; chmod 755 "$T/bin/id"; rm -f /run/hs-boot/started
: > "$T/systemctl.log"; PATH="$T/bin:$PATH" sh "$T/ar/autorun.sh"
want "$(tr '\n' '|' < "$T/systemctl.log")" "kill -s KILL ac50.service|stop ac50.service|start ac50.service|"
grep -q 'do not match their pins: stock restarted' /run/hs-boot/boot.log || { echo "check-hs-os FAIL: autorun pin restart"; exit 1; }
rm -rf "$T" /tmp/hs-boot /tmp/hs-os /run/hs-boot
echo "check-hs-os ok"
