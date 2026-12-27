#!/usr/bin/env bash
# Installs what the game needs in clean systems, with the launcher's own code: once with the lines it shows for
# a terminal, once as its button does. Then starts a 32-bit program, installs DirectPlay and opens a network game.
# usage: distro.sh <image> <folder with the finished window test and dplay.exe> <folder for winetricks' downloads>
# Needs Docker, or what ENGINE names ("podman"). Everything happens in containers, which are removed afterwards.
set -u
docker() { timeout -k 10 1500 ${ENGINE:-docker} "$@"; }        # a step that hangs ends after 25 minutes
image=$1 tool=$(realpath "$2") cache=$(realpath "$3") bad=0 id=swgbm-$$
trap 'docker rm -f $id-terminal $id-button > /dev/null 2>&1' EXIT
note() { echo "$1"; [ "${1:0:5}" != WRONG ] || bad=1; }
root() { local c=$1; shift; docker exec -i -e SWGBM_SETTINGS=/tmp/setup -e DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 "$id-$c" "$@"; }
player() { local c=$1; shift; docker exec -i -u 4321:4321 -w /home/player -e HOME=/home/player -e USER=player -e DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 "$id-$c" "$@"; }
quiet() { "$@" > "$out" 2>&1; local code=$?; [ $code = 0 ] || tail -n 40 "$out" | cut -c1-300; return $code; }

new() {
  docker run -d --name "$id-$1" -v "$tool:/tool:ro" --entrypoint sleep "$image" infinity > /dev/null || exit 1
  # a player, and stand-ins for the password questions: in the container we are the administrator already
  root "$1" sh -c '
    echo "player:x:4321:4321::/home/player:/bin/sh" >> /etc/passwd; echo "player:x:4321:" >> /etc/group
    mkdir -p "$(readlink -m /home)"; mkdir -p /home/player/.cache/winetricks
    if command -v rpm-ostree; then touch /run/ostree-booted; fi     # how an installed one is recognized
    for n in sudo pkexec; do [ -e /usr/bin/$n ] && mv /usr/bin/$n /usr/bin/$n.old; printf "#!/bin/sh\nexec \"\$@\"\n" > /usr/bin/$n; chmod 755 /usr/bin/$n; done
    # what an installed system has, and these small images leave out
    if [ -d /etc/apt ]; then apt-get update -q; DEBIAN_FRONTEND=noninteractive apt-get install -yq tzdata; fi     # asks for the time zone otherwise
    if command -v pacman; then pacman -Sy; fi
    if [ -f /etc/zypp/zypp.conf ]; then sed -i "s/^ *solver.onlyRequires *=.*/solver.onlyRequires = false/" /etc/zypp/zypp.conf; fi' > "$out" 2>&1 || tail "$out"
  docker cp "$cache/." "$id-$1:/home/player/.cache/winetricks/" > /dev/null 2>&1
  root "$1" chown -R 4321:4321 /home/player
}

# as a player who presses Enter at each question; dnf wants a "y", and zypper needs a real terminal for that
type_in() {
  local c=$1 y= code; case "$2" in *dnf*) y=y;; esac
  echo "\$ $2"
  case "$2" in rpm-ostree*) root "$c" rm -f /run/ostree-booted; quiet root "$c" sh -c "$2"; code=$?
      if [ $code != 0 ] && grep -q 'not booted via libostree' "$out"; then      # Bazzite's refuses in a container; dnf installs the same packages
        echo "      rpm-ostree can't be tried here, dnf instead"; quiet root "$c" sh -c "dnf install -y ${2#rpm-ostree install }"; code=$?; fi
      root "$c" touch /run/ostree-booted; return $code;; esac
  yes "$y" 2> /dev/null | quiet root "$c" sh -c "${2//zypper install/zypper --non-interactive install}"
}

contrib() {   # Debian: turns on the part of its sources that has winetricks
  root "$1" sh -c 'for f in /etc/apt/sources.list /etc/apt/sources.list.d/*; do [ -f "$f" ] && sed -i -e "/^Components:/s/main/main contrib/" -e "/^deb /s/ main/ main contrib/" "$f"; done; apt-get update -q' > /dev/null 2>&1
}

multiplayer() {
  local before; player "$1" /tool/window distro run /tool/dplay.exe > "$out" 2>&1; before=$?
  echo "      network game with Wine's own DirectPlay: code $before"
  local done=0
  if [ "$1" = terminal ]; then
    local line; line=$(player terminal /tool/window distro 'winetricks run'); echo "\$ $line"
    quiet player terminal sh -c "$line" && player terminal /tool/window distro 'has directplay' && done=1
  else quiet player "$1" /tool/window distro directplay && done=1; fi
  if [ $done = 1 ]; then note "ok    $1: DirectPlay installed with $(player "$1" sh -c 'winetricks --version 2> /dev/null' | tail -1 | cut -d' ' -f1)"
  else note "WRONG $1: DirectPlay"; player "$1" sh -c 'tail -n 30 "$HOME/.config/SWGBModern/wine setup.log"' | cut -c1-300; return; fi
  if player "$1" /tool/window distro run /tool/dplay.exe > "$out" 2>&1; then note "ok    $1: a network game is created and joined"
  else note "WRONG $1: network game"; tail -n 30 "$out" | cut -c1-300; fi
}

terminal() {
  new terminal
  local name manager needs32 no_winetricks plain=True line
  IFS='|' read -r name manager needs32 no_winetricks < <(root terminal /tool/window distro info)
  echo "$name: $manager, 32-bit package expected: $needs32, winetricks missing: $no_winetricks"
  [ "$manager" != RpmOstree ] || root terminal sh -c 'grep -hs "^[^#]" /etc/rpm-ostreed.conf /usr/etc/rpm-ostreed.conf | sort -u | tr "\n" " "; echo; ls /etc/dnf/dnf.conf.d /usr/share/ublue-os 2> /dev/null | tr "\n" " " | cut -c1-200; echo'
  [ "$manager" != Unknown ] && [ -n "$manager" ] || { note "WRONG terminal: system not recognized"; return; }
  type_in terminal "$(root terminal /tool/window distro wine 64)" || note "WRONG terminal: the command for Wine"
  player terminal /tool/window distro works || plain=False
  if [ $plain = False ]; then
    line=$(root terminal /tool/window distro wine 32); type_in terminal "$line" || note "WRONG terminal: the command with the 32-bit package"
    player terminal /tool/window distro works && note "ok    terminal: Wine runs 32-bit programs, only with the 32-bit package" || { note "WRONG terminal: no 32-bit programs"; return; }
  else note "ok    terminal: Wine runs 32-bit programs, without a 32-bit package"; fi
  if [ "$manager" = Apt ]; then [ "$needs32" != "$plain" ] && note "ok    the launcher knew that" || note "WRONG the launcher expected something else"; fi
  if [ "$no_winetricks" = True ]; then echo "      winetricks needs Debian's contrib"; contrib terminal; fi
  type_in terminal "$(root terminal /tool/window distro winetricks)" || note "WRONG terminal: the command for winetricks"
  multiplayer terminal
}

button() {
  new button
  if ! quiet root button /tool/window distro install; then
    [ "$(root button /tool/window distro info | cut -d'|' -f2)" = RpmOstree ] && { note "ok    button: not offered here"; return; }
    note "WRONG button"; root button sh -c 'tail -n 30 "/tmp/setup/wine setup.log"' | cut -c1-300; return; fi
  head -1 "$out"
  player button /tool/window distro works || { quiet root button /tool/window distro install 32; player button /tool/window distro works; } || { note "WRONG button: no 32-bit programs"; return; }
  note "ok    button: installed, Wine runs 32-bit programs"
  if ! root button sh -c 'command -v winetricks' > /dev/null; then contrib button; quiet root button /tool/window distro install || note "WRONG button: winetricks"; head -1 "$out"; fi
  multiplayer button
}

docker pull -q "$image" || exit 1
work=$(mktemp -d)
for way in terminal button; do ( out=$work/$way.out; $way; exit $bad ) > "$work/$way.txt" 2>&1 & jobs="${jobs:-} $!"
  tail -n +1 -F "$work/$way.txt" 2> /dev/null | sed -u "s/^/[$way] /" >&2 & done         # live, for a run that never gets to its end
for job in $jobs; do wait "$job" || bad=1; done
sleep 1; pkill -P $$ tail; cat "$work/terminal.txt"; echo; cat "$work/button.txt"
[ -d "$cache/directx9" ] || docker cp "$id-terminal:/home/player/.cache/winetricks/directx9" "$cache/" > /dev/null 2>&1
exit $bad
