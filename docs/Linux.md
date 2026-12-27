# The game on Linux

The launcher runs directly on Linux. The game itself is a Windows program, so it needs Wine. Everything comes from the package manager of your distribution.

## Start

1. Download `SWGBModern-linux-x64` from the [latest release](../../../releases/latest).
2. Make it executable. In most file managers, that is under Properties > Permissions. In a terminal: `chmod +x SWGBModern-linux-x64`
3. Start it, choose your game folder and click **PLAY**.

If Wine is missing, click *Install and play*. The launcher installs it with the package manager of your distribution, and your system asks for your password.

*Show the command* tells you what the button does. If you prefer to do it yourself, enter that command in a terminal and then click *Check again*.

If you have Wine already, the launcher uses it. It tries out whether your Wine can run the game, so the version doesn't matter.

## Commands

| Your Linux | Wine | For multiplayer |
|---|---|---|
| Arch Linux, Manjaro, EndeavourOS, CachyOS | `sudo pacman -Syu wine` | `sudo pacman -Syu winetricks` |
| Fedora | `sudo dnf install wine` | `sudo dnf install winetricks` |
| Debian, Ubuntu, Linux Mint, Pop!_OS, Zorin OS | `sudo apt install wine`, and see [below](#the-32-bit-part) | `sudo apt install winetricks cabextract` |
| openSUSE | `sudo zypper install wine` | `sudo zypper install winetricks cabextract` |
| Bazzite, Fedora Silverblue and Kinoite | `rpm-ostree install wine`, then restart | `rpm-ostree install winetricks`, then restart |

If your user may not use `sudo`, which is common on Debian, enter `su -` first. Then enter the commands without `sudo`.

On other distributions, install the packages for Wine and winetricks as your distribution recommends.

**Bazzite, Silverblue and Kinoite:** packages added this way can hold up system updates. [Bazzite's documentation](https://docs.bazzite.gg/Installing_and_Managing_Software/rpm-ostree/) explains this and how to remove them again. The [Steam version](#steam-version) of the game doesn't need them.

**SteamOS (Steam Deck):** the launcher can't install Wine there, because the system is read-only and loses extra packages with each update. The [Steam version](#steam-version) of the game doesn't need it.

**Wine as a Flatpak** doesn't work with the launcher.

### The 32-bit part

The game is a 32-bit program. In many distributions, the normal 64-bit Wine can run it: Arch, Fedora 43 and newer, openSUSE Leap 16.0, Ubuntu 26.04, and Debian after version 13. openSUSE Tumbleweed brings what is needed along. You don't need anything else there.

Debian 12 and 13, and Ubuntu 22.04 and 24.04 build their 64-bit Wine without that part. It is in a package of its own:

```
sudo dpkg --add-architecture i386 && sudo apt update && sudo apt install wine wine32:i386
```

The launcher finds out which one your distribution needs and shows the right command.

## Multiplayer

Network games need Microsoft's DirectPlay. The launcher installs it with `winetricks` from your distribution. Winetricks gets the file (about 110 MB) from an archive, because Microsoft no longer offers it, and checks that it is the original.

On Debian, winetricks is in the part of the package sources called `contrib`, which is off by default. To turn it on, open `/etc/apt/sources.list` as administrator and write `contrib` behind `main` in each line that starts with `deb`. If that file is empty, open `/etc/apt/sources.list.d/debian.sources` and do the same in the lines that start with `Components:`. Then enter `sudo apt update`.

To install DirectPlay yourself, start the launcher once and click *PLAY*, so that it creates its Wine folder. Then enter this:

```
WINEPREFIX="$HOME/.local/share/SWGBModern/wine" winetricks -q directplay
```

On Ubuntu 26.04, winetricks doesn't find a part of Wine by itself. Put `WINESERVER=/usr/lib/x86_64-linux-gnu/wine/wineserver` and a space in front of that line.

Without DirectPlay, you can still play alone. You can add it later with *Set up...* on the Play tab.

## Steam version

Steam has to start this version. It brings its own Proton, so you don't need to install Wine. The launcher can't add DirectPlay there, so this page can't help you with multiplayer in the Steam version.

1. In Steam, right-click the game and choose Properties.
2. Under Launch Options, enter `"/path/to/SWGBModern-linux-x64" %command%`. When you click Play in the launcher, it shows this line with the right path and copies it for you.
3. Click Play in Steam. The launcher opens, and you can start the game there.

## Intro videos

They need FFmpeg from your distribution. The package is called `ffmpeg` nearly everywhere.

## If something doesn't work

- **The game no longer starts.** Click *Reset Wine...* on the Play tab. Your saved games stay. DirectPlay has to be set up again.
- **Problems on Wayland.** Start the launcher with `WAYLAND_DISPLAY= ./SWGBModern-linux-x64` to use X11.
- **You want to know more.** Click *Open logs folder* on the Fixes tab. `wine.log` is about the game and `wine setup.log` about the setup.

## What has been tested

- The game with Wine 11 on one PC, on Wayland and X11, with Expanding Fronts too.
- Network games with two copies on that PC, not between two PCs.
- Installing Wine and DirectPlay, with the button and with the commands, and then a network connection between two small test programs. This was done in clean systems without a screen: Debian 12, 13 and testing, Ubuntu 22.04 to 26.10, Arch, Manjaro, CachyOS, Fedora 43 and 44, openSUSE Leap 16.0 and Tumbleweed, and with the commands on Silverblue 44.
- **Not yet tested:** the game itself with a Wine older than version 11, the password window of each desktop, and distributions that are not in this list.

[How it works](HowItWorks.md#linux) has the technical details.
