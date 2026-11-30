#!/bin/sh
set -u

# This worker owns staging until joined or stopped by the picker session.
if [ "${1:-}" = --prefetch-dsb ]; then
    run=$2
    card=$3
    until [ -f "$run/prefetch-selected" ] || grep -q "first menu display submitted" "$run/session.log"; do
        sleep .1
    done
    . "$run/stage-files.sh" || exit 1
    read -r started rest < /proc/uptime
    printf 'timing D.S.B prefetch started at %s s uptime\n' "$started"
    payload="$card/DSB-Performance"
    studio="$run/os/dsb-os"
    instrument_pid=
    # The catalogue needs Python and two modules. Verify those first so the
    # catalogue scan can overlap the rest of the package copy.
    os_files "$run/files.sha256" dsb-os | awk '
        $2 == "os/dsb-os/studio.py" || $2 == "os/dsb-os/instrument_catalog.py" ||
        index($2, "os/dsb-os/python/bin/") == 1 || index($2, "os/dsb-os/python/lib/") == 1 {
            print
        }
    ' > "$run/prefetch-python.sha256"
    if copy_stage "$payload" "$run" "$run/prefetch-python.sha256" &&
        chmod 700 "$studio/python/bin/"*; then
        (
            PYTHONHOME="$studio/python" "$studio/python/bin/ld-linux-aarch64.so.1" \
                --library-path "$studio/python/lib" "$studio/python/bin/python3.11" -sSB \
                "$studio/studio.py" --prefetch-instruments "$card" "$run/prefetch-instrument-card" \
                > "$run/prefetch-instruments.json.new" || exit 1
            mv "$run/prefetch-instruments.json.new" "$run/prefetch-instruments.json" || exit 1
            read -r instruments_ready rest < /proc/uptime
            printf 'timing D.S.B instrument prefetch ready at %s s uptime\n' "$instruments_ready"
        ) &
        instrument_pid=$!
    fi
    if ! stage_selected_os "$payload" "$run" dsb-os "$card"; then
        : > "$run/prefetch-package-failed"
        exit 1
    fi
    read -r finished rest < /proc/uptime
    printf 'timing D.S.B prefetch verified at %s s uptime\n' "$finished"
    : > "$run/prefetch-package-ready"
    if [ -n "$instrument_pid" ]; then wait "$instrument_pid" || :; fi
    exit 0
fi
run=$1
card=$2
cd "$run" || exit 1
exec >>session.log 2>&1
payload="$card/DSB-Performance"
state="$payload/last-choice"
menu="$run/menu"
. "$run/stage-files.sh"
# A USB-connected Mac can self-assign IPv4 while usb0 on the Sample has IPv6 only.
# Add a link-local address only on that dedicated link and only if it lacks IPv4.
mirror_link=
card_lent=
prefetch_pid=
stop_prefetch() {
    [ -n "$prefetch_pid" ] || return 0
    kill -TERM "-$prefetch_pid" 2>/dev/null || :
    wait "$prefetch_pid" 2>/dev/null || :
    prefetch_pid=
}
finish() {
    result=$?
    trap - EXIT
    stop_prefetch
    if [ -d /run/dsb-fw14-trackout ]; then sh "$run/os/dsb/usb-trackout.sh" stop; fi
    if [ -n "$mirror_link" ]; then ip addr del "$mirror_link" dev usb0 2>/dev/null || :; fi
    if [ -z "$card_lent" ]; then systemctl start --no-block ac50.service; fi
    if [ -d "$card/DSB-Performance" ]; then cp session.log "$card/DSB-Performance/last-session.log"; fi
    exit "$result"
}
trap finish EXIT
trap 'exit 0' TERM INT
systemctl stop ac50.service || exit 1
if [ -d /sys/class/net/usb0 ] && ! ip -4 addr show dev usb0 | grep -q 'inet '; then
    if ip addr add 169.254.155.1/16 dev usb0 scope link; then mirror_link=169.254.155.1/16; fi
fi
export HSOS_FX="$run/hs-pro-fx-ladspa.so" HS25_FX="$run/os/hs25/hs-pro-fx-ladspa.so"
unset HSBOOT_QOL_INFO
export HSBOOT_NOAUTO=1
export HSOS_ROOT="$card" HS25_ROOT="$card" HSOS_USB_CH=2 HS25_REMOTE_MIRROR=1
# Warm Pro on a fresh install or when it was the last selection. Only begin
# once the picker has displayed its first frame.
last_choice=$(cat "$state" 2>/dev/null || :)
if [ -f "$menu/os/dsb-os/os.json" ] && command -v setsid >/dev/null; then
    case "$last_choice" in
        ''|last=dsb-os)
            setsid /bin/sh "$0" --prefetch-dsb "$run" "$card" &
            prefetch_pid=$!
            ;;
    esac
fi
while :; do
    choice=$("$menu/hsrecords" pick "$menu" "$state")
    result=$?
    if [ "$result" = 3 ]; then stop_prefetch; systemctl poweroff && trap - EXIT; exit 0; fi
    [ "$result" = 0 ] || exit 1
    id=$(printf '%s\n' "$choice" | head -n 1)
    if [ "$id" != dsb-os ]; then
        stop_prefetch
        rm -f "$run/prefetch-instruments.json"
    fi
    case "$id" in
        dsb-os) app=./os/dsb-os/studio.sh ;;
        dsb) app=./os/dsb/start.sh ;;
        hs25) app=./os/hs25/hs25 ;;
        fm1) app=./os/fm1/start.sh ;;
        hs20|hs30|hs40|hs60) app=./os/$id/start.sh ;;
        stock) exit 0 ;;
        sd-access)
            card_lent=1
            sh "$menu/boot/sd-access.sh" "$card" "$menu/boot/hsboot"
            result=$?
            if [ "$result" = 3 ]; then exit 1; fi
            card_lent=
            if [ ! -f "$card/DSB-Performance/files.sha256" ]; then exit 1; fi
            if [ "$result" != 0 ]; then
                "$menu/boot/hsboot" splash "" "SD Card Access unavailable" || :
                sleep 2
            fi
            continue ;;

        sxl) app=./os/sxl/start.sh ;;
        *) exit 1 ;;
    esac
    read -r stage_started rest < /proc/uptime
    printf 'timing OS %s staging started at %s s uptime\n' "$id" "$stage_started"
    prefetched=0
    if [ "$id" = dsb-os ] && [ -n "$prefetch_pid" ]; then
        : > "$run/prefetch-selected"
        while [ ! -f "$run/prefetch-package-ready" ] &&
              [ ! -f "$run/prefetch-package-failed" ] && kill -0 "$prefetch_pid" 2>/dev/null; do
            sleep .02
        done
        if [ -f "$run/prefetch-package-ready" ]; then prefetched=1; fi
        stop_prefetch
    fi
    if [ "$prefetched" = 0 ] && ! stage_selected_os "$payload" "$run" "$id" "$card"; then
        "$menu/boot/hsboot" splash "" "OS verification failed" || :
        sleep 2
        continue
    fi
    read -r stage_finished rest < /proc/uptime
    printf 'timing OS %s verified at %s s uptime\n' "$id" "$stage_finished"
    printf 'last=%s\n' "$id" > "$state.new" && mv "$state.new" "$state"
    export HSOS_STEMS_WEIGHTS="$card/DSB-Models/spl4h.bin"
    export HSOS_SPEECH_MODEL="$card/DSB-Models/moonshine-base"
    export HS25_JJ_START=1
    if [ "$id" = dsb-os ] && [ -f "$run/prefetch-instruments.json" ]; then
        DSB_PREFETCHED_INSTRUMENTS="$run/prefetch-instruments.json" "$app"
        result=$?
        rm -f "$run/prefetch-instruments.json"
    else
        "$app"
        result=$?
    fi
    if [ "$id" = dsb-os ] && [ "$result" = 20 ]; then exit 0; fi
    if [ "$result" = 20 ]; then exit 0; fi
    if [ -d /run/dsb-fw14-trackout ]; then sh "$run/os/dsb/usb-trackout.sh" stop || exit 1; fi
    export HSOS_USB_CH=2
    if [ -e /run/hs-os-sd/part ] && [ -f ./os/dsb/sd-access.sh ]; then sh ./os/dsb/sd-access.sh stop; fi
    if [ "$result" = 3 ]; then systemctl poweroff && trap - EXIT; exit 0; fi
    [ "$result" = 0 ] || exit "$result"
done
