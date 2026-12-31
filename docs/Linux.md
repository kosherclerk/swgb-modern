# The game on Linux

The launcher runs directly on Linux. The game itself is a Windows program, so it needs Wine. Everything comes from the package manager of your distribution.

## Start

1. Download `SWGBModern-linux-x64` from the [latest release](../../../releases/latest).
2. Make it executable. In most file managers, that is under Properties > Permissions. In a terminal: `chmod +x SWGBModern-linux-x64`
3. Start it, choose your game folder and click **PLAY**.

If Wine is missing, click *Install and play*. The launcher installs it with the package manager of your distribution, and your system asks for your password.

*Show the command* shows what the button does. You can also enter that command in a terminal yourself and then click *Check again*.

If you already have Wine, the launcher uses it. It runs a quick test to see whether your Wine can start the game, so you don't need a specific version.

## Commands

| Your Linux | Wine | For multiplayer |
|---|---|---|
| Arch Linux, Manjaro, EndeavourOS, CachyOS | `sudo pacman -Syu wine` | `sudo pacman -Syu winetricks` |
| Fedora | `sudo dnf install wine` | `sudo dnf install winetricks` |
| Debian, Ubuntu, Linux Mint, Pop!_OS, Zorin OS | `sudo apt install wine`, and see [below](#the-32-bit-part) | `sudo apt install winetricks cabextract` |
| openSUSE | `sudo zypper install wine` | `sudo zypper install winetricks cabextract` |
| Bazzite, Fedora Silverblue and Kinoite | `rpm-ostree install wine`, then restart | `rpm-ostree install winetricks`, then restart |

On Arch and the systems based on it, the command also updates the rest of your system. Arch recommends this, because installing a new package on an old system can cause problems. The button in the launcher only installs what is missing.

On Debian, your user often doesn't have permission to use `sudo`. In that case, enter `su -` first, and then enter the commands without `sudo`.

If your distribution isn't in this list, look up in its documentation how to install Wine and winetricks.

**Bazzite, Silverblue and Kinoite:** packages that you add this way can block system updates. [Bazzite's documentation](https://docs.bazzite.gg/Installing_and_Managing_Software/rpm-ostree/) explains why, and how to remove them again. The [Steam version](#steam-version) of the game doesn't need them.

**SteamOS (Steam Deck):** the launcher can't install Wine there, because the system is read-only and loses extra packages with each update. The [Steam version](#steam-version) of the game doesn't need it.

**Wine as a Flatpak** doesn't work with the launcher.

### The 32-bit part

The game is a 32-bit program. Whether your Wine can run it depends on the distribution.

**Works with the normal Wine package:** Arch, Fedora 43 and newer, openSUSE, Ubuntu 26.04 and newer, and Debian versions after 13.

**Needs an extra package:** Debian 12 and 13, Ubuntu 22.04 and 24.04. The 32-bit part is in the package `wine32`:

```
sudo dpkg --add-architecture i386 && sudo apt update && sudo apt install wine wine32:i386
```

The launcher finds out what your distribution needs and shows the right command.

## Multiplayer

Network games need Microsoft's DirectPlay. The launcher installs it with `winetricks` from your distribution. Microsoft no longer offers the file (about 110 MB), so winetricks downloads it from a web archive and checks that it is the original.

Without DirectPlay, you can still play alone. You can add it later with *Set up...* on the Play tab.

**Debian only:** winetricks is in a section of the package sources called `contrib`, which is turned off by default. To turn it on:

1. Open `/etc/apt/sources.list` as administrator. In each line that starts with `deb`, add `contrib` after `main`.
2. If that file is empty, open `/etc/apt/sources.list.d/debian.sources` instead, and add `contrib` in the lines that start with `Components:`.
3. Enter `sudo apt update`.

**Installing DirectPlay yourself:** start the launcher and click *PLAY* once, so that it creates its Wine folder. Then enter this command:

```
WINEPREFIX="$HOME/.local/share/SWGBModern/wine" winetricks -q directplay
```

On Ubuntu 26.04, winetricks can't find one part of Wine. Add `WINESERVER=/usr/lib/x86_64-linux-gnu/wine/wineserver` and a space at the beginning of the command.

## Steam version

This version has to be started by Steam. Steam runs it with Proton, so you don't need to install Wine. The launcher can't install DirectPlay there, so we don't know a way to play multiplayer with the Steam version on Linux.

1. In Steam, right-click the game and choose Properties.
2. Under Launch Options, enter `"/path/to/SWGBModern-linux-x64" %command%`. When you click Play in the launcher, it shows this line with the right path and copies it for you.
3. Click Play in Steam. The launcher opens, and you can start the game there.

## Intro videos

The intro videos need FFmpeg. Install it with your package manager. In most distributions, the package is called `ffmpeg`.

## If something doesn't work

- **The game no longer starts.** Click *Reset Wine...* on the Play tab. Your saved games stay. DirectPlay has to be set up again.
- **Problems on Wayland.** Start the launcher with `WAYLAND_DISPLAY= ./SWGBModern-linux-x64` to use X11.
- **Something else is wrong.** Click **Open logs folder** on the Updates tab. `wine.log` contains the messages from the game, and `wine setup.log` those from the setup.

## What has been tested

**The game** was tested on one PC with Wine 11, on Wayland and X11, also with Expanding Fronts. Multiplayer was tested with two copies on that PC.

**The setup** of Wine and DirectPlay was tested on fresh systems without a screen, both with the button and with the commands. A small test program then checked that a network connection works. The systems were:

- Debian 12, 13 and testing
- Ubuntu 22.04 to 26.10
- Arch, Manjaro and CachyOS
- Fedora 43 and 44, and Silverblue 44 (only the commands)
- openSUSE Leap 16.0 and Tumbleweed

**Not tested yet:**

- On Wayland: the pause when you switch to another program, and two monitors with different refresh rates. [Both were changed](HowItWorks.md#linux) after version 2.1.6 and only tested on Windows so far.
- Multiplayer between two Linux PCs
- The game with a Wine older than version 11
- The password window of each desktop
- Other distributions

[How the mod works](HowItWorks.md#linux) has the technical details.
