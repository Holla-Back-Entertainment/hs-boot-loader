#!/bin/sh
# HS Boot session (setsid from autorun.sh, runs from /tmp/hs-boot). Stops stock, shows the menu,
# runs the chosen entry's start script and comes back to the menu when it exits.
# An entry counts as crashed until it has run HEALTHY seconds; two crashes in a row of the same
# entry make Stock the menu's default (hsboot reads and writes the count in hs-boot.state).
#
# Start script contract (autorun/os/<name>/os.json "start"):
#   run with sh, in the foreground, for as long as that OS runs. Environment:
#   HSBOOT_DIR = the card's autorun folder, HSBOOT_OS_DIR = the entry's folder (empty for built-ins),
#   HSBOOT_STOCK = the stock app binary. Exit 100 = "I started stock (ac50.service), boot is done".
#   Exit 101 = the same after a crash: boot is done, and the start stays counted as a crash.
#   Exit 102 = "the user left me on purpose (SHIFT+STOP)": stock was NOT started, not a crash; the menu comes
#   back and waits (no 5 s auto-start, so the OS just quit is not relaunched behind the user's back).
# OSes with no way out of their own (an "autorun" entry, HS FX) get hs-menukey.so first in LD_PRELOAD: SHIFT+STOP held
# 2 s runs back.sh, which stops the OS and brings this menu back (HSBOOT_BACK=1 = started again by back.sh: no auto-start).
#
# D.S.B Boot: the menu is hsrecords (the graphical picker) when the card ships it, else (or if it fails) hsboot's
# text menu. An entry of kind "autorun" is an OS's unchanged release autorun folder (os/<name>/autorun.json):
# run as the firmware (and SampleBoot, MIT, Paxi / pxcm: boot/NOTICE.txt) would run it: sh <its script> as root
# from its folder; when that returns, an app must be up within GRACE s, else stock starts and the start stays
# counted as a crash. Its files carry no pins (they are the user's own copy of that OS's release).
DIR="$1"
FW="$2"                                         # sha256 of each stock app this card was tested on (space separated)
RUN=/tmp/hs-boot
HSBOOT="$RUN/hsboot"
STATE="$DIR/hs-boot.state"
STOCK="${HSBOOT_STOCK_BIN:-/usr/bin/MPC Sample}"   # override: build-host dry run only
HEALTHY=120
GRACE=${HSBOOT_GRACE:-60}                       # s a third-party OS gets to bring its app up (override: checks only)
SETTLE=${HSBOOT_SETTLE:-15}                     # s before "an app is up" is believed (SampleBoot's 15 s)
ROOT_FILES="mpcqol.conf"                        # card-root files an OS reads from "the folder above its own"
WATCH_PROCS="MPC Sample|sample-base|mpcsimple"

# Boot history: the last HISTN boots' logs kept on the card (boot-history.log), this boot's in last-boot.log, so a
# user can send what happened without a repro. Rolled once at the top of the next boot; refreshed at each pick.
HISTN=${HSBOOT_HISTORY:-10}
roll_history() {
    [ "$HISTN" -gt 0 ] 2>/dev/null && [ -s "$DIR/last-boot.log" ] || return 0
    { cat "$DIR/boot-history.log" 2>/dev/null; cat "$DIR/last-boot.log"; printf '\n'; } |
        awk -v n="$HISTN" '/^== boot / { b++ } { l[NR] = $0; k[NR] = b } END { for (i = 1; i <= NR; i++) if (k[i] > b - n) print l[i] }' \
        > "$DIR/boot-history.tmp" 2>/dev/null && mv -f "$DIR/boot-history.tmp" "$DIR/boot-history.log" 2>/dev/null
}
save_log() {
    [ "$HISTN" -gt 0 ] 2>/dev/null || return 0
    { printf '== boot %s up %s s ==\n' "$(date '+%F %T')" "$(cut -d' ' -f1 /proc/uptime)"; cat /run/hs-boot/boot.log; } > "$DIR/last-boot.log" 2>/dev/null
}

# Volume safety (opt-in, HSBOOT_VOLSAFE=1; UNTESTED on hardware): the first codec playback-volume control is set to 0
# before stock is cut off so its output does not pop, and put back before any OS or stock starts. The old value is
# kept in /run so a crash cannot lose it; vol_up is idempotent.
VOLFILE=/run/hs-boot/vol
vol_down() {
    [ -n "${HSBOOT_VOLSAFE:-}" ] && command -v amixer >/dev/null 2>&1 && [ ! -f "$VOLFILE" ] || return 0
    VID=$(amixer controls 2>/dev/null | grep -i 'Playback Volume' | sed -n 1p | sed 's/^numid=\([0-9]*\).*/\1/')
    [ -n "$VID" ] || return 0
    VV=$(amixer cget numid="$VID" 2>/dev/null | sed -n 's/^ *: values=\(.*\)$/\1/p' | sed -n 1p)
    [ -n "$VV" ] || return 0
    printf '%s %s\n' "$VID" "$VV" > "$VOLFILE" && amixer cset numid="$VID" 0,0 >/dev/null 2>&1
}
vol_up() {
    [ -f "$VOLFILE" ] || return 0
    read -r VID VV < "$VOLFILE"
    amixer cset numid="$VID" "$VV" >/dev/null 2>&1
    rm -f "$VOLFILE"
}
log() { echo "$(date '+%F %T') $*"; }
stock() { log "-> stock ($1)"; vol_up; save_log; systemctl start ac50.service; exit 0; }

# An app is up: the stock unit is active, a process holds the surface MIDI port, or a known app process runs.
alive() {
    systemctl is-active --quiet ac50.service 2>/dev/null && { WHY="ac50.service active"; return 0; }
    WHO=$("$HSBOOT" surface-busy 2>/dev/null) && { WHY="surface port held by $WHO"; return 0; }
    for c in /proc/[0-9]*/comm; do
        { read -r P < "$c"; } 2>/dev/null || continue
        case "|$WATCH_PROCS|" in *"|$P|"*) WHY="process $P"; return 0 ;; esac
    done
    return 1
}

# An OS's own release autorun folder ($1 = folder, $2 = its start script): SampleBoot's way. Returns 0 when its
# app is up (boot is done), 1 when none came up (the caller starts stock; the crash stays counted).
run_autorun() {
    M="$1"; S="${2#"$1"/}"; CARD=${DIR%/*}
    for f in $ROOT_FILES; do                    # card-root settings shown in os/, where the OS looks for them
        [ -f "$CARD/$f" ] || continue
        { [ -f "$DIR/os/$f" ] || cp "$CARD/$f" "$DIR/os/$f"; } 2>/dev/null &&
            mount --bind "$CARD/$f" "$DIR/os/$f" 2>/dev/null && log "$f: card root's file shown in os/" ||
            log "$f: could not show the card root's file in os/"
    done
    if [ -e "$M/sampleboot.inplace" ]; then     # the OS takes "the folder above its own" for the card: run it from autorun/
        # our state file is under autorun/: keep a view of it before the OS's folder covers autorun/
        if mkdir -p /run/hs-boot/autorun && mount --bind "$DIR" /run/hs-boot/autorun 2>/dev/null; then
            if mount --bind "$M" "$DIR" 2>/dev/null; then
                STATE=/run/hs-boot/autorun/hs-boot.state; M="$DIR"; log "$ID runs from autorun/ (sampleboot.inplace)"
            else
                umount /run/hs-boot/autorun 2>/dev/null; log "$ID: could not bind it over autorun/: runs from its folder"
            fi
        else log "$ID: could not keep a view of autorun/: runs from its folder"; fi
    fi
    log "-> $ID: sh $M/$S"
    (cd "$M" && HSBOOT_MENUKEY="$MENUKEY" LD_PRELOAD="$MENUKEY${MENUKEY:+${LD_PRELOAD:+:}}$LD_PRELOAD" sh "$M/$S")
    log "$ID: its autorun returned $?: waiting for its app"
    i=0
    while [ "$i" -lt "$GRACE" ]; do
        sleep 1; i=$((i + 1))
        if [ -e /run/hs-boot/back ]; then       # SHIFT+STOP while its app is still coming up: back.sh (case 1) only stops the
            # app, a watchdog (SampQOL's qol-run.sh) restarts it and it would look "up" again. Stop the OS properly here.
            log "$ID: SHIFT+STOP while waiting for its app: closing it, back to the menu"
            for p in $(pidof sh 2>/dev/null); do
                tr '\0' ' ' < "/proc/$p/cmdline" 2>/dev/null | grep -qE 'qol-run\.sh|launcher\.sh' && kill -TERM "$p"
            done
            killall -TERM "MPC Sample" 2>/dev/null
            sleep 2; killall -KILL "MPC Sample" 2>/dev/null
            return 2
        fi
        [ "$i" -ge "$SETTLE" ] && alive && { log "$ID: app up after ${i}s ($WHY)"; return 0; }
    done
    alive && { log "$ID: app up ($WHY)"; return 0; }
    log "$ID: no app after ${GRACE}s"
    return 1
}

[ -d "$DIR" ] && [ -x "$HSBOOT" ] || stock "missing $DIR or $HSBOOT"
echo $$ > /run/hs-boot/pid
printf '%s\n%s\n' "$DIR" "$FW" > /run/hs-boot/session    # for back.sh
rm -f /run/hs-boot/back
MENUKEY=
FW_OK=
prepare_menukey() {
    [ -z "$MENUKEY" ] || return 0
    P=$(grep -E '  boot/(back\.sh|hs-menukey\.so)$' "$RUN/pins" 2>/dev/null)
    if [ "$(printf '%s\n' "$P" | grep -c .)" = 2 ] &&
       cp "$DIR/boot/back.sh" "$DIR/boot/hs-menukey.so" "$RUN/" &&
       chmod 644 "$RUN/hs-menukey.so" &&
       (cd "$RUN" && printf '%s\n' "$P" | sed 's#  boot/#  #' | sha256sum -c >/dev/null 2>&1); then
        MENUKEY="$RUN/hs-menukey.so"
    else
        log "no SHIFT+STOP menu key (back.sh / hs-menukey.so missing or not matching their pins)"
    fi
}

# The stock binary is ~100 MB: hashed at low priority behind the menu (the user is still choosing), read on a pick.
FWJOB=
start_fw_hash() {
    [ -z "$FWJOB" ] || return 0
    rm -f "$RUN/fw"
    ( nice -n 19 sha256sum "$STOCK" 2>/dev/null | cut -d' ' -f1 > "$RUN/fw.tmp" && mv "$RUN/fw.tmp" "$RUN/fw" ) &
    FWJOB=$!
}
check_firmware() {
    [ -z "$FW_OK" ] || return 0
    [ -z "$FWJOB" ] || wait "$FWJOB" 2>/dev/null
    HAVE=$(cat "$RUN/fw" 2>/dev/null)
    if [ -z "$HAVE" ]; then                     # job missing or failed: hash it now
        HAVE=$(sha256sum "$STOCK" 2>/dev/null); HAVE=${HAVE%% *}
    fi
    [ -n "$HAVE" ] || stock "firmware hash unavailable"
    case " $FW " in *" $HAVE "*) FW_OK=1 ;; *) stock "stock app is not a tested firmware" ;; esac
}

roll_history
vol_down
# Open the picker without staging entry helpers or hashing the stock binary.
systemctl stop ac50.service 2>/dev/null
killall -9 -q "MPC Sample" 2>/dev/null
start_fw_hash                                   # behind the menu, not after the pick
BACK=${HSBOOT_BACK:-}                           # 1 = the menu is back after a deliberate exit: wait for a pick
while :; do
    # ponytail: tmpfs log, emptied past 256 KB (appended to, so truncating in place is safe)
    [ "$(wc -c < /run/hs-boot/boot.log 2>/dev/null || echo 0)" -gt 262144 ] && : > /run/hs-boot/boot.log
    rc=1
    if [ -x "$RUN/hsrecords" ] && grep -q '  boot/hsrecords$' "$RUN/pins"; then
        rc=0
        HSBOOT_MANAGE=1 HSBOOT_NOAUTO="$BACK" "$RUN/hsrecords" pick "$DIR" "$STATE" > "$RUN/choice" || rc=$?
        if [ "$rc" -eq 3 ]; then
            log "power off"
            sync
            poweroff
            exit 0
        fi
    fi
    if [ "$rc" -ne 0 ]; then
        [ -x "$RUN/hsrecords" ] && log "record menu failed: text menu"
        HSBOOT_MANAGE=1 HSBOOT_NOAUTO="$BACK" "$HSBOOT" pick "$DIR" "$STATE" > "$RUN/choice" || stock "menu exit $?"
    fi
    BACK=
    { IFS= read -r ID; IFS= read -r START; IFS= read -r OSDIR; IFS= read -r KIND; } < "$RUN/choice"
    [ -n "$ID" ] || stock "no choice"
    if [ "$ID" = hs-manage ]; then             # Manage: hide, show, restore or remove os/ folders (hsboot, RAM copy)
        log "manage"
        "$HSBOOT" manage "$DIR" "$RUN/pins" || log "manage exit $?"
        save_log
        BACK=1                                  # whatever happened, the menu comes back and waits; Stock is always on it
        continue
    fi
    if [ "$ID" = sd-access ]; then
        check_firmware
        P=$(grep '  boot/sd-access\.sh$' "$RUN/pins" 2>/dev/null)
        if [ -n "$P" ] && cp "$START" "$RUN/sd-access.sh" &&
           (cd "$RUN" && printf '%s\n' "$P" | sed 's#  boot/#  #' | sha256sum -c >/dev/null 2>&1); then
            AR=$( { sha256sum < "$DIR/autorun.sh"; } 2>/dev/null)
            sh "$RUN/sd-access.sh" "$DIR" "$HSBOOT"
            case "$?" in
                0)  # Update: a new loader was copied on. This loader's pins are in RAM, so it must not keep picking.
                    if [ "$( { sha256sum < "$DIR/autorun.sh"; } 2>/dev/null)" != "$AR" ]; then
                        "$HSBOOT" notice "Update installed" "Restart to finish" "${HSBOOT_UPDATE_WAIT:-5}" 2>/dev/null ||
                            sleep "${HSBOOT_UPDATE_WAIT:-5}"
                        stock "update installed: restart to finish"
                    fi ;;
                3) log "SD Card Access: USB still holds the card"; exit 1 ;;
                *) stock "SD Card Access could not return to the menu" ;;
            esac
        else
            stock "SD Card Access helper does not match its pin"
        fi
        BACK=1
        continue
    fi
    "$HSBOOT" started "$STATE" "$ID" || log "boot state not saved"
    vol_up
    log "picked $ID at up $(cut -d' ' -f1 /proc/uptime) s"
    save_log &
    [ "$ID" = stock ] && stock "chosen"
    # The picker has put up the launch screen. Verify only the chosen entry.
    check_firmware
    if [ "$KIND" = autorun ]; then              # a third-party OS's own release: no pins (not ours to pin)
        "$HSBOOT" splash "$ID" "Loading" 2>/dev/null
        prepare_menukey
        run_autorun "$OSDIR" "$START"; rc=$?
        [ "$rc" = 0 ] && { "$HSBOOT" ok "$STATE" "$ID"; save_log; exit 0; }   # its app is up: not a crash
        [ "$rc" = 2 ] && { rm -f /run/hs-boot/back; BACK=1; continue; }   # the user left it on purpose: menu, wait for a pick
        stock "$ID started no app"
    fi
    P=$(awk -v a="  os/$ID/" -v b="  boot/$ID.sh" 'index($0, a) || substr($0, length($0) - length(b) + 1) == b' "$RUN/pins")
    [ -z "$P" ] || (cd "$DIR" && echo "$P" | sha256sum -c >/dev/null 2>&1) || stock "$ID files do not match their pins"

    prepare_menukey
    log "-> $ID ($START)"; save_log
    ( sleep "$HEALTHY" && "$HSBOOT" ok "$STATE" "$ID" && log "$ID ran ${HEALTHY}s: healthy" && save_log ) &
    TIMER=$!
    HSBOOT_DIR="$DIR" HSBOOT_OS_DIR="$OSDIR" HSBOOT_STOCK="$STOCK" HSBOOT_MENUKEY="$MENUKEY" sh "$START"
    CODE=$?
    kill "$TIMER" 2>/dev/null
    wait "$TIMER" 2>/dev/null

    [ "$(systemctl is-system-running 2>/dev/null)" = stopping ] && exit 0
    if [ "$CODE" = 100 ]; then
        "$HSBOOT" ok "$STATE" "$ID"             # a hand-over to stock is not a crash
        log "$ID handed over to stock"; save_log
        exit 0
    fi
    if [ "$CODE" = 102 ]; then
        "$HSBOOT" ok "$STATE" "$ID"             # a deliberate exit is not a crash
        log "$ID exited to the menu"; save_log
        BACK=1
        continue
    fi
    [ "$CODE" = 101 ] && { log "$ID crashed and handed over to stock"; save_log; exit 0; }
    log "$ID exited, code $CODE"; save_log
done
