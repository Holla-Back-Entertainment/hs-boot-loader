# Shared by the integrated root launcher and session. Source only after checking
# this helper against the launcher's verified files.sha256 in RAM.
menu_files() {
    awk '
        {
            path = $2
            sub(/^\.\//, "", path)
            if (path == "hsrecords" || path == "boot/hsboot" ||
                path == "boot/sd-access.sh" ||
                path ~ /^boot\/art\/[^\/]+$/ ||
                path ~ /^os\/[^\/]+\/(os\.json|dsb-cover\.png|dsb-record\.png|dsb-record\.txt|start\.sh|studio\.sh)$/)
                print $1, " " path
        }
    ' "$1"
}

os_files() {
    awk -v id="$2" '
        {
            path = $2
            sub(/^\.\//, "", path)
            studio = id ~ /^(dsb-os|dsb|fm1|hs20|hs30|hs40|hs60)$/
            if (index(path, "os/" id "/") == 1 ||
                (id == "sxl" && path == "boot/sxl-bootstrap.sha256") ||
                (studio && (index(path, "os/dsb-os/") == 1 ||
                            path == "os/dsb/usb-trackout.sh" || path ~ /^hs-[^\/]+\.so$/)))
                print $1, " " path
        }
    ' "$1"
}

# Copied files are executable only where the caller explicitly sets their modes.
# Already-staged files are retained but verified again for each selection.
copy_stage() (
    source=$1
    target=$2
    pins=$3
    test -s "$pins" || exit 1
    while read -r digest path; do
        case "$path" in /*|../*|*/../*|*/..|..|"") exit 1 ;; esac
        case "$digest" in *[!0-9a-f]*|"") exit 1 ;; esac
        test "${#digest}" = 64 || exit 1
        if [ ! -f "$target/$path" ]; then
            case "$path" in
                */*) dir="$target/${path%/*}"; [ -d "$dir" ] || mkdir -p "$dir" || exit 1 ;;
            esac
            cp "$source/$path" "$target/$path.new" || exit 1
            mv "$target/$path.new" "$target/$path" || exit 1
        fi
    done < "$pins"
    cd "$target" || exit 1
    if ! sha256sum -c "$pins"; then
        # Drop only invalid RAM copies so a later pick can retry the SD read.
        while read -r digest path; do
            value=$(sha256sum "$path" 2>/dev/null) || value=
            if [ "${value%% *}" != "$digest" ]; then rm -f "$path"; fi
        done < "$pins"
        exit 1
    fi
)

make_menu() (
    payload=$1
    run=$2
    mkdir -p "$run/menu" || exit 1
    menu_files "$run/files.sha256" > "$run/menu.sha256"
    copy_stage "$payload" "$run/menu" "$run/menu.sha256" || exit 1
    # The picker checks that each declared start path exists. The HS25 program
    # is several MB, so use a catalogue-only marker until the user selects it.
    grep -Eq '  (\./)?os/hs25/hs25$' "$run/files.sha256" || exit 1
    test -f "$run/menu/os/hs25/os.json" || exit 1
    : > "$run/menu/os/hs25/hs25"
    chmod 700 "$run/menu/hsrecords" "$run/menu/boot/hsboot"
)

stage_selected_os() (
    payload=$1
    run=$2
    id=$3
    card_mount=${4:-$card}
    case "$id" in dsb-os|dsb|hs25|fm1|hs20|hs30|hs40|hs60|sxl) ;; *) exit 1 ;; esac
    os_files "$run/files.sha256" "$id" > "$run/selection.sha256"
    copy_stage "$payload" "$run" "$run/selection.sha256" || exit 1
    case "$id" in
        hs25) chmod 700 "$run/os/hs25/hs25" "$run/os/hs25/hs-legacy" "$run/os/hs25/hs-transfer" ;;
        sxl)
            (cd "$card_mount" && sha256sum -c "$run/boot/sxl-bootstrap.sha256") || exit 1
            chmod 700 "$run/os/sxl/start.sh"
            ;;
        *)
            chmod 700 "$run/os/dsb-os/studio.sh" "$run/os/dsb-os/dsb-juce" \
                "$run/os/dsb-os/dsb-model-handoff" "$run/os/dsb-os/hs-import" "$run/os/dsb-os/hs-transfer" \
                "$run/os/dsb-os/hs-stems" "$run/os/dsb-os/hs-speech" "$run/os/dsb-os/hs-legacy" "$run/os/dsb-os/hs-demucs" \
                "$run/os/dsb-os/python/bin/"* || exit 1
            if [ "$id" != dsb-os ]; then chmod 700 "$run/os/$id/start.sh" || exit 1; fi
            if [ "$id" = dsb ]; then
                chmod 700 "$run/os/dsb/hsos" "$run/os/dsb/hs-import" "$run/os/dsb/hs-transfer" \
                    "$run/os/dsb/hs-stems" "$run/os/dsb/hs-speech" "$run/os/dsb/hs-legacy" || exit 1
            fi
            ;;
    esac
)
