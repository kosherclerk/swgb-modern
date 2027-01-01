#!/usr/bin/env bash
# Packs what the game tests need under Wine, for a PC without the compiler: the tests, the
# built DLLs and the agent. Start them there with tools/test/wine.sh.
# usage: winekit.sh <file.tar.gz> [folder with an older build's DLLs, packed as build/old]
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../.." && pwd); to=$(realpath -m "$1")
top=$(mktemp -d); trap 'rm -rf "$top"' EXIT; kit=$top/swgbm-wine-tests
mkdir -p "$kit"/{tools/test,config,build/out,build/agent,src/launcher/Core}
(cd "$here" && py -3.15 -c 'import gamelib; gamelib.Agent.build()')
cp "$here"/{*.py,agent.cpp,agent_start.cpp,wine.sh} "$kit/tools/test/"
cp "$root/config/SWGBModern.ini" "$kit/config/"
cp "$root/src/launcher/Core/Hotkeys.cs" "$kit/src/launcher/Core/"                      # the game's own hotkeys, for scrollkeys.py
cp "$root"/build/out/{ddraw,dsound}.dll "$kit/build/out/"
cp "$root"/build/agent/{agent.dll,agent_start.exe} "$kit/build/agent/"
if [ $# -gt 1 ]; then mkdir "$kit/build/old"; cp "$2"/{ddraw,dsound}.dll "$kit/build/old/"; fi
chmod +x "$kit/tools/test/wine.sh"
tar -C "$top" --owner=0 --group=0 --mode=u+rwX,go+rX -czf "$to" swgbm-wine-tests
