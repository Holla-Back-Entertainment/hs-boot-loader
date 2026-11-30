#!/bin/sh
# The loader invokes this verified RAM copy with its card directory and picker.
# Use the MPC Sample's stock USB gadget scheme to lend the removable SD disk.
set -eu
entry=$1
picker=$2
gadget=/sys/kernel/config/usb_gadget/ac50
function_dir="$gadget/functions/mass_storage.block"
lun="$function_dir/lun.0"
lock_name=.mpc-sample-deploy.lock
card=
part=
switched=
unmounted=
locked=

fail() { printf 'SD Card Access: %s\n' "$*" >&2; exit 1; }
mount_for() {
    while read -r dev path rest; do
        [ "$dev" = "$part" ] || continue
        printf '%s\n' "$path" | sed 's/\\040/ /g'
        return
    done < /proc/mounts
}

finish() {
    result=$?
    trap - EXIT
    if [ -n "$switched" ]; then
        az0x-usb-gadget switch || :
        i=0
        while [ -e "$function_dir" ] && [ "$i" -lt 50 ]; do
            sleep 0.1
            i=$((i + 1))
        done
        if [ -e "$function_dir" ]; then
            printf '%s\n' 'SD Card Access: USB still holds the card' >&2
            exit 3
        fi
    fi
    if [ -n "$unmounted" ] && [ -z "$(mount_for)" ]; then
        edisksctl mount "$part" || exit 1
    fi
    if [ -n "$locked" ]; then
        mounted=$(mount_for)
        [ -n "$mounted" ] || fail 'card did not remount'
        lock="$mounted/$lock_name"
        if [ "$(cat "$lock/owner" 2>/dev/null)" = "$owner" ]; then
            rm -f "$lock/owner"
            rmdir "$lock"
        fi
        [ "$mounted" = "$card" ] || fail 'card remounted at a new path'
    fi
    exit "$result"
}

command -v az0x-usb-gadget >/dev/null || fail 'USB switching is unavailable'
command -v edisksctl >/dev/null || fail 'card remount is unavailable'
[ -d "$gadget" ] && [ ! -e "$function_dir" ] || fail 'USB gadget is already in use'
while read -r dev path rest; do
    case "$dev" in /dev/mmcblk[0-9]p[0-9]*) ;; *) continue ;; esac
    mountpoint=$(printf '%s\n' "$path" | sed 's/\\040/ /g')
    case "$entry" in "$mountpoint"|"$mountpoint"/*) card=$mountpoint; part=$dev ;; esac
done < /proc/mounts
[ -n "$part" ] || fail 'loader is not on an SD partition'
disk=${part%p*}
[ "$(cat "/sys/class/block/${disk#/dev/}/device/type")" = SD ] || fail 'device is not a removable SD card'
while read -r dev path rest; do
    case "$dev" in "$disk"|"$disk"p*)
        [ "$dev" = "$part" ] && [ "$(printf '%s\n' "$path" | sed 's/\\040/ /g')" = "$card" ] ||
            fail 'another mount is using the SD card' ;;
    esac
done < /proc/mounts
if grep -qs "^$disk" /proc/swaps; then fail 'the SD card holds swap'; fi
"$picker" sd-access confirm || exit 0
cd /
lock="$card/$lock_name"
mkdir "$lock" || fail 'the SD card is busy'
owner="hs-boot-sd-access $$ $(date -u)"
if ! printf '%s\n' "$owner" > "$lock/owner"; then
    rm -f "$lock/owner"
    rmdir "$lock"
    exit 1
fi
locked=1
trap finish EXIT
# Complete a USB loan before returning to the boot menu. Ignore external
# termination while the computer may still be writing to the card.
trap 'exit 1' HUP INT TERM
sync
umount "$card" || fail 'the SD card is in use'
unmounted=1
[ -z "$(mount_for)" ] || fail 'the SD card is still mounted'
switched=1
az0x-usb-gadget switch sd-access || fail 'USB did not enter SD Card Access'
i=0
while [ ! -e "$lun/file" ] && [ "$i" -lt 50 ]; do
    sleep 0.1
    i=$((i + 1))
done
[ -e "$lun/file" ] || fail 'USB storage is unavailable'
printf '1\n' > "$lun/removable"
[ -z "$(mount_for)" ] || fail 'the card mounted during the USB handoff'
udc=$(cat "$gadget/UDC")
[ -n "$udc" ] || fail 'USB controller is unavailable'
trap '' HUP INT TERM
printf '%s\n' "$disk" > "$lun/file"
"$picker" sd-access wait "$lun/file" "/sys/class/udc/$udc/state" || {
    # Retain the loan until an eject or cable disconnect if the display fails.
    connected=
    while [ -n "$(cat "$lun/file" 2>/dev/null)" ]; do
        case "$(cat "/sys/class/udc/$udc/state" 2>/dev/null)" in
            configured) connected=1 ;;
            'not attached') [ -z "$connected" ] || break ;;
        esac
        sleep 1
    done
}
sync
