<div align="center">

<img src="ps4/icon0.png" alt="" width="120">

# BetterOrbita

**A home screen for a jailbroken PS4 that looks and moves like the PS5's.**

Based on **[Orbita by kiabi-design](https://github.com/kiabi-design/Ps5-ui-)**, who designed and wrote the launcher. [Please star the original too.](https://github.com/kiabi-design/Ps5-ui-)

<img src="docs/betterorbita.gif" alt="Moving through the games, then opening Dcord from the Media tab" width="100%">

</div>

The games in the pictures do not exist: their covers are drawn by [a small program](tools/run/covers.cpp), so that no real game's art is here.

> [!WARNING]
> - Tested on **one** console: an ordinary PS4 with firmware 14.02 and GoldHEN. That was version 2.48, the same program under its old name. **2.50 itself has only run in the simulator so far**; please say how it goes.
> - To answer the PS button, it puts a small service into `/system/vsh/app/IFPS00002`, as the original does. It writes there only when a file differs, and reads every file back. **Settings → Pin main menu** turns the service off.
> - The changes are vibecoded: an AI (Claude) wrote them, and one person tested them on a real console.

## Install

1. Download a package from [Releases](../../releases): **BetterOrbita** alone, or **BetterOrbita+Dcord** with the add-on. Install one of them, not both.
2. Copy it to `/data/pkg` or a USB drive, and install it from GoldHEN's Package Installer. It takes the place of Orbita if you have that: they are the same app (IFPS00001).
3. Open it with GoldHEN running. From then on the PS button opens it. **Power → Go to the PS4 home menu** gives the button back until you open it again.
4. For **Open after boot** to work, switch on AutoRun in GoldHEN's settings.

## What it adds to Orbita

**Motion**, timed picture by picture against a video of a PS5 at 60 frames a second:

- The outline does not slide. It goes out, a light crosses the new item from the side you came from, and the outline opens around it. At rest two lights go round it.
- The row and the page move on springs. The game's name and buttons come up after the picture, not with it.
- Holding Cross presses an item in; letting go opens it. When a game starts, the menu fades first and the game's picture stays.
- Backgrounds melt into each other and are sharp at once: the pictures of the neighbours are read ahead.

**The screen**

- Three tabs: Games, Media and Homebrew. L1 and R1 change them, and **Options → Move to another tab** moves an app.
- Of the console's own apps, the launcher shows PS5 Remote Play, the Media Gallery, Explorar, the PlayStation Store and PS Plus, taken from `app.db` by their names. The PlayStation Store and Explorar are pinned at the start of the home row, Store first, and Explorar is the one selected when the launcher starts. The Homebrew Store (`NPXS39041`) is an app like the others. They open, but Options has no **Delete** for them.
- After the pinned ones comes a **GoldHEN** tile, which opens GoldHEN's own page. The top bar's first button is your PS4 profile's picture, round as on the PS5, and it opens the profile. A picture at `/data/orbita/avatar.png` or `.jpg` is used for it; without one, a plain silhouette.
- At start, the PS5 background with its warm light and golden particles comes up while the apps load. The particles fade out, and then the launcher's own screen melts in.
- **Game Library**, the last tile of the home row: its games and apps in two tabs, Games and Apps, with a count and a sort (recent, A-Z, Z-A or size). The covers are square and the same size as the PS5's, and **Options** on a title opens a menu like the home screen's: patch menu, information, rename, another tab, delete.
- **Settings → Customize**: the background (game pictures, one colour, or your own picture from `/data/orbita/wallpaper.png` or `.jpg`), its colour and brightness, the outline, the order, and the tab it opens with. With game pictures, a title with no picture of its own, such as the console's apps, shows the PS5's background, with its light.
- Quiet music, made by the program itself. `/data/orbita/music.wav` replaces it, and **Settings → Music** turns it off.
- The letters are the console's own font, read from the console. It is not in the package.

**Speed.** Measured on the console on 28 December, in 6,236 pictures: 9.3 ms a picture on average, 17.9 ms with a menu open, and 1.7 ms when only the outline moves; at 60 pictures a second there are 16.7 ms for each, so a menu can miss some. The slowest single one took 156 ms. Only what changed is drawn, on four threads.

## The add-on: Dcord

`BetterOrbita+Dcord` has [Dcord PS4](https://github.com/Bib5/dcord-ps4), a Discord client, as one of the apps on the home screen: chat, calls, calls that go on in games, and sharing the screen. It opens without leaving the home screen, and the call goes on when you go back. The Dcord app itself is hidden from the list while it is inside.

### Share logs, if you want to help

There is one PS4 to test on. If you want to contribute, turn on **Settings → Privacy → Share logs** in Dcord. **It is off unless you turn it on**, and `BetterOrbita` without Dcord sends nothing at all.

- **Once a day it sends** firmware, PS4 or Pro, how fast things are drawn, memory, errors, and the codes of the games that were started (like CUSA00419).
- **It does not send** messages, names, anything about the account, Discord's numbers for people and channels, or IP addresses.
- What went last stays on the console, word for word, in `/data/ps4-discord-report.txt`.
- It goes through a small program at Cloudflare into a private repository on GitHub. Cloudflare sees your IP address, as any site you visit does; the program does not write it down.

### Before you use it


Read [its warnings](https://github.com/Bib5/dcord-ps4#readme) first: unofficial clients break Discord's Terms of Service, and calls in games work only on firmware 14.02.

**Known problem:** after Dcord was used, the console sometimes does not go into rest mode: the light keeps pulsing white. Turn the console off instead. The cause is not known yet.

## What the original has and this does not

This started from Orbita's code of 24 December 2026, before its version 2.20: its favourites and themes are not here. The Library's options menu has no favourites, since favourites are not here either. Open after boot and the Library were ported from Orbita (see Credits). If you want the rest, use [the original](https://github.com/kiabi-design/Ps5-ui-/releases). The version numbers of the two have nothing to do with each other.

## Credits

- **[kiabi-design](https://github.com/kiabi-design)** made [Orbita](https://github.com/kiabi-design/Ps5-ui-): the launcher itself, its design, folders, trophies, patch menu, the PS button's service, the open-after-boot payload (`ps4/autostart.c`, `ps4/autorun.h`, `ps4/hen_ini.h`, GPL-3.0), the Library page (`ps4/library.h`, `ps4/library_icon.h`, `ps4/rtl.h`, GPL-3.0), and the picture on the icon. All of BetterOrbita stands on that work.
- **[abhi245y](https://github.com/abhi245y)** made [dcord](https://github.com/abhi245y/dcord), the PS5 client that Dcord PS4 is a port of.
- [Itemzflow](https://github.com/LightningMods/Itemzflow) by LightningMods: `jb.prx`, which came with Orbita.
- [OpenOrbis](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain), [GoldHEN](https://github.com/GoldHEN/GoldHEN), [stb](https://github.com/nothings/stb) and [SQLite](https://www.sqlite.org/).

BetterOrbita is a fork of its own: kiabi-design has not reviewed or approved it. If something here is broken, please [say so here](../../issues), not to them.

## Build

You need a Mac with Apple silicon and Rosetta, Homebrew's `llvm@18`, [OpenOrbis](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) 0.5.4 in `~/.local/openorbis`, and the [SQLite amalgamation](https://www.sqlite.org/download.html).

```bash
SQLITE=<folder with sqlite3.c> bash ps4/build-mac.sh                    # ps4/build/BetterOrbita-<version>.pkg
make -C ../dcord-ps4 inside                                             # dcord-ps4 1.2 or newer
SQLITE=<...> DCORD=../dcord-ps4 bash ps4/build-mac.sh                   # ps4/build-dcord/BetterOrbita+Dcord-<version>.pkg
```

`tools/run/run.sh` runs the real program on the Mac with a simulated console, checks it, and can film it. The original's `ps4/build.sh` and its GitHub workflow are unchanged and were not tried with this code.

## Licence

[GPL-3.0](LICENSE), like the original. In `BetterOrbita+Dcord`, the part from Dcord PS4 is AGPL-3.0-or-later. Its source is attached to each [release](../../releases), in the version that is inside; the project is [here](https://github.com/Bib5/dcord-ps4). Not affiliated with Sony or Discord.
