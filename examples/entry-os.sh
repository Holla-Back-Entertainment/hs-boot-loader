#!/bin/sh
# HS OS entry (the card's autorun/os/hs-os/start.sh, run by boot.sh after the menu). Stops the
# stock app the way run-trial.sh does, copies hsos, the HS effects library and hs-stems to RAM (the card is noexec)
# and runs it; hsos finds the card from HSBOOT_DIR (pads in <card>/HS-OS/pads). When hsos exits:
# exit 102 after a clean exit (SHIFT+STOP: back to the HS Boot menu, stock stays stopped),
# 101 after anything else (stock starts, boot.sh counts the crash).
# Nothing on internal storage changes.
# hsos handles SHIFT+STOP itself (it saves first), so its folder needs an empty file "hs-own-exit": without it the
# loader's own SHIFT+STOP could close hsos in the middle of that save.
# This script runs from RAM (it copies itself to /tmp first): a shell reading its script off the card keeps the card
# busy, and SD Card Access (PROJECT, sd-access.sh in hsos) must unmount it.
case "$0" in
/tmp/hs-os-sh/*) ;;
*) mkdir -p /tmp/hs-os-sh && cp "$0" /tmp/hs-os-sh/start.sh && exec sh /tmp/hs-os-sh/start.sh "$@" ;;
esac
cd /
RUN=/tmp/hs-os
CARD=$(CDPATH= cd -- "$HSBOOT_DIR/.." && pwd)       # wherever this card is mounted
PMDOWN=/sys/devices/platform/sound/fe410000.i2s-ak4558-hifi/pmdown_time

systemctl stop ac50.service 2>/dev/null
killall -q "MPC Sample" 2>/dev/null && sleep 1
[ -w "$PMDOWN" ] && echo 3600000 > "$PMDOWN"        # keep the codec powered: no speaker amp pop
CODE=1
if rm -rf "$RUN" && mkdir -p "$RUN" && cp "$HSBOOT_OS_DIR/hsos" "$RUN/hsos" && chmod 755 "$RUN/hsos"; then
    { cp "$HSBOOT_OS_DIR/hs-base.so" "$RUN/" && cp "$HSBOOT_OS_DIR/hs-pro-fx-ladspa.so" "$RUN/"; } 2>/dev/null || echo "hs-os: effects library copy failed, inserts unavailable"
    # the stems engine runs from RAM; its 78 MB weights stay on the card (read once per split)
    { cp "$HSBOOT_OS_DIR/hs-stems" "$RUN/" && chmod 755 "$RUN/hs-stems"; } 2>/dev/null || echo "hs-os: no stems engine, stems off"
    { cp "$HSBOOT_OS_DIR/hs-import" "$RUN/hs-import" && chmod 755 "$RUN/hs-import"; } 2>/dev/null || echo "hs-os: no importer, MPC import unavailable"
    HSOS_IMPORT="$RUN/hs-import" HSOS_ROOT="$CARD" HSOS_STEMS="$RUN/hs-stems" HSOS_STEMS_WEIGHTS="$HSBOOT_OS_DIR/spl4h.bin" \
        "$RUN/hsos" > /run/hs-boot/hsos.log 2>&1
    CODE=$?
else
    echo "hs-os: copy to $RUN failed"
fi
if [ -e /run/hs-os-sd/part ]; then                    # hsos left the card lent (a crash): card back, USB MIDI back
    echo "hs-os: SD Card Access still on: $(sh "$RUN/sd-access.sh" stop 2>&1 | tail -n 1)"
fi
if [ "$CODE" = 3 ]; then                             # the power key was tapped: power off, as stock does
    echo "hs-os: power key: power off"
    /tmp/hs-boot/hsboot splash "" "Shutting down" 2>/dev/null
    # a power-off is not a crash: mark it healthy now, boot.sh is killed by the shutdown before it can
    /tmp/hs-boot/hsboot ok "$HSBOOT_DIR/hs-boot.state" "${HSBOOT_OS_DIR##*/}" 2>/dev/null
    sync; poweroff; exit 100
fi
[ "$CODE" = 0 ] && { echo "hs-os: hsos exited cleanly: back to the HS Boot menu"; exit 102; }
echo "hs-os: hsos exited $CODE: stock"
systemctl start ac50.service
exit 101
