#!/usr/bin/env bash

BKU=.bku
TRACKED=$BKU/tracked_files
HISTORY=$BKU/history.log
INIT=$BKU/init.log
INITIAL=$BKU/initial_diffs
COMMITS=$BKU/commits
NEXT=$BKU/next_seq
ROOT=$(pwd -P)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

die() {
    echo "$1" >&2
    exit 1
}

check_root() {
    [[ -d $BKU ]] || die "Must be a BKU root folder."
}

get_file() {
    FILE=$(realpath -m --relative-to="$ROOT" "$1") || exit 1
    case "$FILE" in
        ..|../*) die "Error: File must be inside the BKU root folder." ;;
        .bku|.bku/*) die "Error: Cannot track BKU metadata." ;;
    esac
}

tracked() {
    grep -Fxq -- "$1" "$TRACKED"
}

make_diff() {
    diff -u --label old --label new -- "$1" "$2" > "$3"
    local r=$?
    [[ $r -le 1 ]] || exit 1
}

build_version() {
    local file="$1" out="$2" n i d
    : > "$out"
    d="$INITIAL/$file.diff"
    [[ -f $d ]] || exit 1
    [[ ! -s $d ]] || patch --silent "$out" < "$d" || exit 1
    n=$(cat "$NEXT")
    for ((i=1; i<n; i++)); do
        d="$COMMITS/$i/$file.diff"
        [[ ! -s $d ]] || patch --silent "$out" < "$d" || exit 1
    done
}

choose_files() {
    FILES=()
    if [[ $# -eq 1 ]]; then
        get_file "$1"
        tracked "$FILE" || die "Error: $FILE is not tracked."
        FILES=("$FILE")
    else
        mapfile -t FILES < "$TRACKED"
    fi
}

add_one() {
    get_file "$1"
    [[ -f $FILE ]] || die "Error: $FILE does not exist."
    tracked "$FILE" && die "Error: $FILE is already tracked."
    mkdir -p "$(dirname "$INITIAL/$FILE.diff")"
    make_diff /dev/null "$FILE" "$INITIAL/$FILE.diff"
    echo "$FILE" >> "$TRACKED"
    echo "Added $FILE to backup tracking."
}

remove_schedule() {
    crontab -l 2>/dev/null | grep -Fv " # BKU:$ROOT" > "$TMP/cron"
    crontab "$TMP/cron" 2>/dev/null
}

cmd_init() {
    [[ ! -e $BKU ]] || die "Error: Backup already initialized in this folder."
    mkdir -p "$INITIAL" "$COMMITS"
    : > "$TRACKED"
    : > "$HISTORY"
    echo 1 > "$NEXT"
    date '+%H:%M-%d/%m/%Y: BKU Init.' > "$INIT"
    echo "Backup initialized."
}

cmd_add() {
    local f
    if [[ $# -eq 1 ]]; then
        add_one "$1"
    else
        while IFS= read -r f; do add_one "$f"; done < <(find . -type f ! -path './.bku/*' | sort)
    fi
}

cmd_status() {
    local f r
    choose_files "$@"
    [[ ${#FILES[@]} -gt 0 ]] || die "Error: Nothing has been tracked."
    for f in "${FILES[@]}"; do
        build_version "$f" "$TMP/old"
        diff -u --label old --label new -- "$TMP/old" "$f" > "$TMP/diff"
        r=$?
        if [[ $r -eq 0 ]]; then
            echo "$f: No changes"
        elif [[ $r -eq 1 ]]; then
            echo "$f:"
            tail -n +3 "$TMP/diff"
        else
            exit 1
        fi
    done
}

cmd_commit() {
    [[ $# -ge 1 && -n $1 ]] || die "Error: Commit message is required."
    local message="$1" f seq id names=""
    shift
    choose_files "$@"
    mkdir -p "$TMP/commit"
    : > "$TMP/commit/files"

    for f in "${FILES[@]}"; do
        build_version "$f" "$TMP/old"
        if ! cmp -s "$TMP/old" "$f"; then
            mkdir -p "$(dirname "$TMP/commit/$f.diff")"
            make_diff "$TMP/old" "$f" "$TMP/commit/$f.diff"
            echo "$f" >> "$TMP/commit/files"
        fi
    done

    [[ -s $TMP/commit/files ]] || die "Error: No change to commit."
    seq=$(cat "$NEXT")
    mv "$TMP/commit" "$COMMITS/$seq"
    echo $((seq + 1)) > "$NEXT"
    id=$(date '+%H:%M-%d/%m/%Y')

    while IFS= read -r f; do
        echo "Committed $f with ID $id."
        [[ -z $names ]] && names="$f" || names="$names,$f"
    done < "$COMMITS/$seq/files"
    echo "$id: $message ($names)." >> "$HISTORY"
}

cmd_history() {
    cat "$HISTORY" "$INIT"
}

restore_one() {
    local f="$1" c="$2"
    build_version "$f" "$TMP/current"
    cp "$TMP/current" "$TMP/previous"
    patch --silent -R "$TMP/previous" < "$COMMITS/$c/$f.diff" || exit 1
    cat "$TMP/previous" > "$f"
    echo "Restored $f to its previous version."
}

cmd_restore() {
    local seq last i f found
    seq=$(cat "$NEXT")
    last=$((seq - 1))

    if [[ $# -eq 1 ]]; then
        choose_files "$1"
        f=${FILES[0]}
        found=0
        for ((i=last; i>=1; i--)); do
            if [[ -f $COMMITS/$i/$f.diff ]]; then found=$i; break; fi
        done
        [[ $found -ne 0 ]] || die "Error: No previous version available for $f"
        restore_one "$f" "$found"
    else
        [[ $last -ge 1 && -s $COMMITS/$last/files ]] || die "Error: No file to be restored."
        while IFS= read -r f; do restore_one "$f" "$last"; done < "$COMMITS/$last/files"
    fi
}

cmd_schedule() {
    command -v crontab >/dev/null || die "Error: cron is not installed."
    local timing label script line
    if [[ $1 == --off ]]; then
        remove_schedule
        echo "Backup scheduling disabled."
        return
    fi
    case "$1" in
        --daily) timing='0 0 * * *'; label=daily ;;
        --hourly) timing='0 * * * *'; label=hourly ;;
        --weekly) timing='0 0 * * 1'; label=weekly ;;
        *) exit 1 ;;
    esac
    script=$(command -v bku 2>/dev/null)
    [[ -n $script ]] || script=$(realpath "$0")
    remove_schedule
    line="$timing cd \"$ROOT\" && \"$script\" commit \"Scheduled backup\" # BKU:$ROOT"
    echo "$line" >> "$TMP/cron"
    crontab "$TMP/cron" || exit 1
    echo "Scheduled $label backups at $label."
}

cmd_stop() {
    [[ -d $BKU ]] || die "Error: No backup system to be removed."
    command -v crontab >/dev/null && remove_schedule
    rm -rf "$BKU"
    echo "Backup system removed."
}

[[ $# -ge 1 ]] || exit 1
CMD=$1
shift

case "$CMD" in
    init) [[ $# -eq 0 ]] || exit 1; cmd_init ;;
    stop) [[ $# -eq 0 ]] || exit 1; cmd_stop ;;
    add|status|restore) [[ $# -le 1 ]] || exit 1; check_root; "cmd_$CMD" "$@" ;;
    commit) [[ $# -le 2 ]] || exit 1; check_root; cmd_commit "$@" ;;
    history) [[ $# -eq 0 ]] || exit 1; check_root; cmd_history ;;
    schedule) [[ $# -eq 1 ]] || exit 1; check_root; cmd_schedule "$1" ;;
    *) exit 1 ;;
esac
