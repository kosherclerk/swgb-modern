#!/usr/bin/env bash
# Runs the game tests on Linux: Windows' Python drives the game inside Wine.
# usage: wine.sh <folder with Windows' python.exe> <game folder> wayland|x11 [what run.py takes]
# The game folder must be a copy: the tests put the mod and their settings into it. They use
# a Wine prefix of their own (SWGB_PREFIX, default: wine-prefix beside the tests).
# wine.sh stop ends a run and its game at once. It ends only what runs in that prefix.
# To run it in parts, name tests: wine.sh <python> <game> wayland camera zoom
# From the embeddable Python package, delete python315._pth first: with it, Python doesn't
# find modules beside a script.
set -eu
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../.." && pwd)
export WINEPREFIX="${SWGB_PREFIX:-$root/wine-prefix}"
if [ "${1:-}" = stop ]; then exec wineserver -k; fi
python=$(realpath "$1"); game=$(realpath "$2"); desktop=$3; shift 3
export WINEDLLOVERRIDES="ddraw,dsound=n,b;mscoree,mshtml=;winemenubuilder.exe=" WINEDEBUG="${WINEDEBUG:-fixme-all}"
export SWGB_GAME="Z:$game" SWGB_WINE=1 SWGB_BESIDE=1 SWGB_SLOW="${SWGB_SLOW:-2}" SWGB_OUT="Z:$root/build/pictures"
mkdir -p "$root/build/pictures"
if pgrep -il battlegrounds; then echo "a game is running: close it first"; exit 1; fi
wineserver -w 2>/dev/null || true   # the last run's: all programs of a prefix share its way to the screen
case $desktop in
  wayland) unset DISPLAY ;;
  x11) unset WAYLAND_DISPLAY ;;
  *) echo "wayland or x11, not $desktop"; exit 2 ;;
esac
[ -e "$WINEPREFIX/system.reg" ] || { mkdir -p "$WINEPREFIX"; wine wineboot --init; }
cd "$here"
# the desktop doesn't count the tests' input: without this it switches the screen off meanwhile
awake=(); command -v systemd-inhibit >/dev/null && awake=(systemd-inhibit --what=idle --who=SWGBModern --why='game tests')
trap "wineserver -k" INT TERM
code=0; "${awake[@]}" wine "$python/python.exe" run.py "${@:-all}" --wine || code=$?
wineserver -k || true               # a game that a failed test left open
exit $code
