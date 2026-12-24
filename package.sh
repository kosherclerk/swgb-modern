#!/usr/bin/env bash
# Builds the DLLs, embeds them in the launcher and publishes dist/SWGBModern.exe
set -e
cd "$(dirname "$0")"
./build.sh
mkdir -p src/launcher/Payload dist
cp build/out/ddraw.dll build/out/dsound.dll src/launcher/Payload/
cp config/SWGBModern.ini src/launcher/Payload/
VER="${1:-$(grep -oP '(?<=<Version>)[^<]+' src/launcher/SWGBModern.csproj)}"
# a .NET SDK installed for this user only, without administrator rights
if [ -d "$HOME/.dotnet/sdk" ]; then export DOTNET_ROOT="$(cygpath -w "$HOME/.dotnet")" PATH="$HOME/.dotnet:$PATH"; fi
dotnet publish src/launcher/SWGBModern.csproj -c Release -p:Version="$VER" -o build/publish
cp build/publish/SWGBModern.exe dist/SWGBModern.exe
ls -la dist
