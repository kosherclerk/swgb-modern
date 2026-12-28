#!/usr/bin/env bash
# Builds the DLLs, embeds them in the launcher and publishes it:
# dist/SWGBModern.exe for Windows and dist/SWGBModern-linux-x64 for Linux
set -e
cd "$(dirname "$0")"
VER="${1:-$(grep -oP '(?<=<Version>)[^<]+' src/launcher/SWGBModern.csproj)}"
VERSION="$VER" ./build.sh
mkdir -p src/launcher/Payload dist
cp build/out/ddraw.dll build/out/dsound.dll src/launcher/Payload/
cp config/SWGBModern.ini src/launcher/Payload/
# a .NET SDK installed for this user only, without administrator rights
if [ -d "$HOME/.dotnet/sdk" ]; then export DOTNET_ROOT="$(cygpath -w "$HOME/.dotnet")" PATH="$HOME/.dotnet:$PATH"; fi
export AVALONIA_TELEMETRY_OPTOUT=1        # its build would send statistics to Avalonia's makers
for system in win-x64 linux-x64; do
  dotnet publish src/launcher/SWGBModern.csproj -c Release -r $system -p:Version="$VER" -o build/publish/$system
done
cp build/publish/win-x64/SWGBModern.exe dist/SWGBModern.exe
cp build/publish/linux-x64/SWGBModern dist/SWGBModern-linux-x64
ls -la dist
