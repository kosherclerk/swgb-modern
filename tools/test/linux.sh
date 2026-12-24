#!/usr/bin/env bash
# Starts the finished launcher on Linux, on Wayland and on X11 as far as they are running, and
# checks that it takes the right one, opens its window and closes when asked.
# usage: linux.sh <SWGBModern-linux-x64>
# It gets a home folder of its own, so the player's settings and games are not touched.
set -u
exe=$(realpath "$1"); bad=0; own=$(mktemp -d); trap 'rm -rf "$own"' EXIT
export XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}" HOME="$own" SWGBM_SETTINGS="$own/settings"
unset XDG_DATA_HOME XDG_CONFIG_HOME
mkdir -p "$own/Game" "$SWGBM_SETTINGS"; echo x > "$own/Game/battlegrounds_x1.exe"
echo "{\"GameDir\":\"$own/Game\",\"Profile\":\"enhanced\",\"Language\":\"en\",\"CheckUpdates\":false}" > "$SWGBM_SETTINGS/launcher.json"
chmod +x "$exe"
try() {   # name, what the log must say, environment
  local name=$1 want=$2; shift 2
  find "$own" -name 'launcher*.log' -delete
  env "$@" "$exe" > "$own/out.txt" 2>&1 & local p=$!
  for i in $(seq 60); do sleep .5; grep -rqs 'window opened' --include='launcher*.log' "$own" && break; kill -0 $p 2>/dev/null || break; done
  sleep 2; local alive=0; kill -0 $p 2>/dev/null && alive=1
  kill $p 2>/dev/null; wait $p 2>/dev/null
  local said; said=$(grep -rhs 'window opened' --include='launcher*.log' "$own")
  if [ $alive = 1 ] && grep -q "$want" <<< "$said"; then echo "ok    $name: ${said#*window opened: }"
  else echo "WRONG $name: ${said:-no window}, running: $alive"; cat "$own/out.txt"; find "$own" -name 'launcher*.log' -exec tail -n 20 {} +; bad=1; fi
}
[ -n "${WAYLAND_DISPLAY:-}" ] && try 'Wayland by default' 'Wayland' A=1
[ -n "${DISPLAY:-}" ] && try 'X11 without Wayland' 'X11' WAYLAND_DISPLAY= XDG_SESSION_TYPE=x11
[ -n "${DISPLAY:-}" ] && try 'X11 when Wayland does not answer' 'X11' WAYLAND_DISPLAY=not-there
[ -n "${WAYLAND_DISPLAY:-}${DISPLAY:-}" ] || { echo 'WRONG there is no desktop to start it on'; bad=1; }
exit $bad
