#!/usr/bin/env bash

if [[ $# -ne 1 ]]; then
    echo "Usage: ./setup.sh --install|--uninstall" >&2
    exit 1
fi

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
SUDO=""
[[ $EUID -eq 0 ]] || SUDO="sudo"

if [[ "$1" == "--install" ]]; then
    echo "Checking dependencies..."

    missing=0
    for cmd in bash diff patch crontab realpath find cmp; do
        command -v "$cmd" >/dev/null || missing=1
    done

    if [[ $missing -eq 1 ]]; then
        if ! $SUDO apt-get update >/dev/null 2>&1 || \
           ! $SUDO apt-get install -y bash diffutils patch cron coreutils findutils >/dev/null 2>&1; then
            echo "Error: Failed to install packages. Please check your package manager or install them manually." >&2
            exit 1
        fi
    fi

    [[ -f "$SCRIPT_DIR/bku.sh" ]] || exit 1
    echo "All dependencies installed."
    $SUDO cp "$SCRIPT_DIR/bku.sh" /usr/local/bin/bku || exit 1
    $SUDO chmod 755 /usr/local/bin/bku || exit 1
    echo "BKU installed to /usr/local/bin/bku."

elif [[ "$1" == "--uninstall" ]]; then
    echo "Checking BKU installation..."

    if [[ ! -f /usr/local/bin/bku ]]; then
        echo "Error: BKU is not installed in /usr/local/bin/bku." >&2
        echo "Nothing to uninstall." >&2
        exit 1
    fi

    echo "Removing BKU from /usr/local/bin/bku..."
    $SUDO rm -f /usr/local/bin/bku || exit 1

    echo "Removing scheduled backups..."
    crontab -l 2>/dev/null | grep -v ' # BKU:' | crontab - 2>/dev/null

    echo "BKU successfully uninstalled."
else
    echo "Usage: ./setup.sh --install|--uninstall" >&2
    exit 1
fi
