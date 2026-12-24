#!/bin/bash
# Shared by the Steam Play tool and direct launches.
GAMEROOT="$(cd "$(dirname "$0")" && pwd)" || exit 1
cd "$GAMEROOT" || exit 1

# macOS drops DYLD_* variables when Steam starts /bin/bash (a protected binary), so Steam also passes its overlay
# as STEAM_DYLD_INSERT_LIBRARIES; Valve's hl2.sh does the same.
if [ -n "$STEAM_DYLD_INSERT_LIBRARIES" ] && [ -z "$DYLD_INSERT_LIBRARIES" ]; then
	export DYLD_INSERT_LIBRARIES="$STEAM_DYLD_INSERT_LIBRARIES"
fi
export DYLD_LIBRARY_PATH="$GAMEROOT/bin${DYLD_LIBRARY_PATH:+:$DYLD_LIBRARY_PATH}"
export FONTCONFIG_FILE="${FONTCONFIG_FILE:-$GAMEROOT/fonts.conf}"
export SSL_CERT_FILE="${SSL_CERT_FILE:-/etc/ssl/cert.pem}"
export LC_NUMERIC=C
# Steam sets the app ID when it launches the game; started by hand, the game still runs as Black Mesa.
export SteamAppId="${SteamAppId:-362890}"
ulimit -n 2048

# Steam can supply a default -game before the player's launch options.
# Pass exactly one selection to Source, preserving quoted paths across restarts.
game=bms
args=()
while [ "$#" -gt 0 ]; do
    case "$1" in
        -game)
            if [ -z "${2-}" ] || [[ "$2" == -* ]]; then
                echo "Expected a game folder after -game." >&2
                exit 2
            fi
            game=$2
            shift 2 ;;
        *) args+=("$1"); shift ;;
    esac
done

# A Workshop subscription installs Blue Shift in the game's Steam library.
# Prefer a manually installed copy if the player already has one there.
if [ "$game" = bshift ] && [ ! -f bshift/gameinfo.txt ]; then
    workshop="$GAMEROOT/../../workshop/content/362890/2424633574/bshift"
    if [ ! -f "$workshop/gameinfo.txt" ]; then
        echo "Blue Shift is missing. Install Workshop item 2424633574 or a local bshift folder." >&2
        exit 1
    fi
    game=$(cd "$workshop" && pwd -P) || exit 1
fi
set -- -game "$game" "${args[@]}"

LOGS="$HOME/Library/Logs/Black Mesa"
mkdir -p "$LOGS" || exit 1
LOG="$LOGS/play-$(date +%m%d-%H%M%S)-$$.log"
echo "Black Mesa log: $LOG"

# bms_osx may be universal (Apple silicon and Intel). exec starts the slice that matches this shell, so a Steam or
# terminal running under Rosetta would start the Intel slice on Apple silicon: ask for the native one there.
# /usr/bin/arch is protected and drops DYLD_*; -e passes them on to the game.
run=("$GAMEROOT/bms_osx")
if [ "$(/usr/sbin/sysctl -n sysctl.proc_translated 2>/dev/null)" = 1 ] && /usr/bin/file "$GAMEROOT/bms_osx" | grep -q 'arm64$'; then
	run=(/usr/bin/arch -arm64 -e "DYLD_LIBRARY_PATH=$DYLD_LIBRARY_PATH")
	[ -n "$DYLD_INSERT_LIBRARIES" ] && run+=(-e "DYLD_INSERT_LIBRARIES=$DYLD_INSERT_LIBRARIES")
	run+=("$GAMEROOT/bms_osx")
fi

STATUS=42
while [ $STATUS -eq 42 ]; do
	"${run[@]}" "$@" >> "$LOG" 2>&1
	STATUS=$?
done
exit $STATUS
