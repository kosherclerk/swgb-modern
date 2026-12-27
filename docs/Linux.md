# The game on Linux

The launcher runs directly on Linux. The game itself is a Windows program, so it needs Wine. The launcher helps you set it up.

## Start

1. Download `SWGBModern-linux-x64` from the [latest release](../../../releases/latest).
2. Make it executable. In most file managers, that is under Properties > Permissions. In a terminal: `chmod +x SWGBModern-linux-x64`
3. Start it, choose your game folder and click **PLAY**.

If Wine is missing, the launcher asks how you want to get it:

| | Automatic (recommended) | With the packages of your Linux |
|---|---|---|
| **What you get** | [GE-Proton](https://github.com/GloriousEggroll/proton-ge-custom), a community build of the Wine that Steam uses | The Wine of your distribution |
| **What you do** | Click *Download and play* | Enter [one command](#commands-for-wine) in a terminal |
| **Administrator password** | No | Yes |
| **Download** | About 800 MB | Usually less |
| **Updates** | When you click *Look for a newer version* | Together with your system |

If you have Wine already, the launcher uses it. It tries out whether your Wine can run the game, so the version doesn't matter.

You can change your choice later: click *Set up...* in the *Linux* section on the Play tab.

## Commands for Wine

You only need these if you don't use the automatic setup. The game is a 32-bit program, and some distributions have that part of Wine in a separate package.

| Your Linux | Command |
|---|---|
| Ubuntu, Linux Mint, Pop!_OS, Zorin OS, Debian | `sudo dpkg --add-architecture i386 && sudo apt update && sudo apt install wine wine32:i386` |
| Fedora | `sudo dnf install wine` |
| Arch Linux, Manjaro, EndeavourOS, CachyOS | `sudo pacman -Syu wine` |
| openSUSE Tumbleweed | `sudo zypper install wine wine-32bit` |
| openSUSE Leap | `sudo zypper install wine` |

Then click *Check again* in the launcher.

**Steam Deck (SteamOS), Bazzite, Fedora Silverblue and Kinoite:** use the automatic setup. The system part of these can't be changed with a simple command.

**Other distributions:** use the automatic setup, or install the package for Wine with its 32-bit part. Automatic setup needs Python 3.10 or newer, and most distributions have it.

**Wine as a Flatpak** doesn't work with the launcher.

## Multiplayer

The game needs Microsoft's DirectPlay for network games. The launcher offers it in the same window (109 MB). Microsoft no longer has this file, so it comes from the Internet Archive.

Without DirectPlay, you can still play alone.

## Steam version

Steam has to start this version, and it brings its own Proton, so you don't need to set up Wine. The launcher can't add DirectPlay there, so this page can't help you with multiplayer in the Steam version.

1. In Steam, right-click the game and choose Properties.
2. Under Launch Options, enter `"/path/to/SWGBModern-linux-x64" %command%`. When you click Play in the launcher, it shows this line with the right path and copies it for you.
3. Click Play in Steam. The launcher opens, and you can start the game there.

## Intro videos

They need FFmpeg from your distribution. The package is called `ffmpeg` nearly everywhere.

## If something doesn't work

- **The game no longer starts.** Click *Reset Wine...* on the Play tab. Your saved games stay.
- **It stopped working after a Proton update.** Click *Set up...* and go back to the version before.
- **It doesn't work well with your Wine.** Click *Set up...*, then *Use Proton instead...*.
- **Problems on Wayland.** Start the launcher with `WAYLAND_DISPLAY= ./SWGBModern-linux-x64` to use X11.
- **You want to know more.** The log folder has `wine.log` for the game and `wine setup.log` for the setup. The button is on the Fixes tab.

## What has been tested

- The game with Wine 11 on one PC, on Wayland and X11, with Expanding Fronts too.
- Network games with two copies on that PC, not between two PCs.
- **Not yet tested:** the game with Proton, with older versions of Wine, and on other distributions.

[How it works](HowItWorks.md#linux) has the technical details.
