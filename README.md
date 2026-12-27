# Quietpage

A quiet place to read on a Linux tablet. Quietpage shows e-books, plays audiobooks and keeps your notes, in black on paper, with no
animations and nothing asking for your attention. It can be **the whole login session** of a tablet, or **a normal app** on your desktop.

<p>
<img src="docs/page.png" width="24%" alt="A page of Moby-Dick">
<img src="docs/library.png" width="24%" alt="The library, with book covers">
<img src="docs/player.png" width="24%" alt="An audiobook playing">
<img src="docs/notes.png" width="24%" alt="Notes, grouped by book and notebook">
</p>
<p>
<img src="docs/select.png" width="24%" alt="Words picked on a page, to save as a note or voice memo">
<img src="docs/looks.png" width="24%" alt="Fonts and themes">
<img src="docs/night.png" width="24%" alt="The same page in a dark theme">
<img src="docs/lock.png" width="24%" alt="The lock screen">
</p>
<img src="docs/wide.png" width="97%" alt="Two pages side by side on a wide screen">

## What it does

- **Reads** EPUB, MOBI, FB2, PDF and CBZ, with six reading fonts, or your own. One page upright, two side by side.
- **Plays audiobooks**, with chapters, speed and a sleep timer: M4B, MP3, Opus, Ogg and FLAC. They go on while the screen is locked.
- **Keeps notes.** Pick words on a page, or a moment in an audiobook, and add a note or a voice memo. Notes are grouped by book and by
  notebook, can be searched, and lead back to where you made them. They are plain Markdown files in `~/Notes`.
- **Gets books** from [Audiobookshelf](https://www.audiobookshelf.org), [Jellyfin](https://jellyfin.org) and SMB, NFS, SFTP or WebDAV
  shares, and keeps your place in step with those two servers.
- **Organises books** on shelves, which are just folders in `~/Books`.
- **Looks how you like:** paper and e-ink themes, dark ones, one for day and one for night, or any base16 file.
- Also has drawings (with Xournal++) and a terminal.

As a session it also has an on-screen keyboard, a lock screen, Wi-Fi, Bluetooth, sound and brightness menus, rotation, sleep times, and
power and volume buttons that work like a phone's.

## Install

Quietpage is written for Arch Linux and distributions based on it, and also runs on NixOS. It needs Qt 6.8 or newer and a Wayland session.

### On Arch, as a package

```bash
mkdir -p quietpage && cd quietpage && curl -LO https://raw.githubusercontent.com/suds-mcduff/quietpage/main/packaging/PKGBUILD && makepkg -si
```

This needs `base-devel`. It builds Quietpage and installs it with pacman, so `sudo pacman -R quietpage` removes it again. For a new
version, run it again. The package lists optional extras for network shares, drawings, the terminal, Wi-Fi, Bluetooth and rotation.

An AUR package will follow once the AUR opens for new accounts again.

### On NixOS, or with Nix

To try it as an app, without installing anything:

```bash
nix run github:suds-mcduff/quietpage
```

To install it, with its login session and lock screen, add the flake to your system's:

```nix
{
  inputs.quietpage.url = "github:suds-mcduff/quietpage";

  outputs = { nixpkgs, quietpage, ... }: {
    nixosConfigurations.tablet = nixpkgs.lib.nixosSystem {
      modules = [
        ./configuration.nix
        quietpage.nixosModules.default
        { programs.quietpage.enable = true; }
      ];
    };
  };
}
```

The programs for network shares, drawings, the terminal and Wi-Fi come with it. The Wi-Fi, Bluetooth and rotation menus also need
`networking.networkmanager.enable`, `hardware.bluetooth.enable` and `hardware.sensor.iio.enable`. It is tested on x86_64 with NixOS 26.11;
aarch64 is offered but untested. On other distributions, a Nix build may not find your graphics driver.

### From source

```bash
sudo pacman -S --needed base-devel cmake ffmpeg git python-fonttools labwc layer-shell-qt libmupdf libpulse mpv polkit-qt6 qt6-declarative qt6-wayland wlr-randr
```

```bash
git clone https://github.com/suds-mcduff/quietpage && cd quietpage && cmake -B build -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=OFF && cmake --build build && sudo cmake --install build
```

Building fetches the reading fonts, about 15 MB. It is too much work for a tablet with 2 GB of memory: build on a PC with
`makepkg` in the `packaging` folder and copy the finished package over.

To remove a source install: `sudo xargs rm < build/install_manifest.txt`. Your books, notes and settings stay.

## Use it your way

**As an app.** Start Quietpage from your app menu. It is then a window like any other: it leaves the lock, screen, rotation and power
to your desktop. Drawings are only in the session.

**As a login session.** Pick *Quietpage* on your login screen (tested with SDDM; others that list Wayland sessions should show it too). It runs in
[labwc](https://labwc.github.io), a small Wayland compositor. *Log out* in its power menu brings you back.

**In your own session.** Start `quietpage --login-session` in a wlroots compositor, such as sway, and tie your keys to:

| Button | Command |
|---|---|
| Power | `pkill -USR1 -x quietpage` |
| Volume up | `pkill -RTMIN+1 -x quietpage` |
| Volume down | `pkill -RTMIN+2 -x quietpage` |

Only labwc has been tested. Another compositor needs `wlr-output-management` for the screen and rotation, and
`wlr-layer-shell` for drawings. For the power button, also keep the system from shutting down on a press, as
[quietpage-session](session/quietpage-session.in) does.

### Fitting it to your device

The session finds the screen and a fitting size by itself. To change that, copy the settings file and edit it:

```bash
mkdir -p ~/.config/quietpage && cp /usr/share/quietpage/session/session.conf ~/.config/quietpage/
```

On NixOS the file is in `/run/current-system/sw/share/quietpage/session/`, and the copy needs `chmod u+w`.

| Setting | For |
|---|---|
| `OUTPUT` | which screen to use |
| `SCALE` | how large everything is |
| `ROTATION` | a sensor that turns the screen the wrong way: try 90, 180 and 270 |
| `TRANSFORM` | a panel that is mounted sideways and has no sensor |

For other keys or window rules, copy `rc.xml` from the same folder. It is an ordinary
[labwc configuration](https://labwc.github.io/labwc-config.5.html).

### Where things are

| | |
|---|---|
| `~/Books` | books and audiobooks; each folder is a shelf |
| `~/Notes`, `~/Memos`, `~/Drawings` | Markdown, Opus and Xournal++ files |
| `~/.local/share/quietpage` | your places, servers, added fonts and themes |
| `~/.config/quietpage` | settings |
| `~/.cache/quietpage` | covers, and the log of the last session |

Sign-ins to your servers are kept in `~/.local/share/quietpage/sources.json`. Only your user can read it, but it isn't encrypted.

## Limitations

**Quietpage was built for one tablet, a Chuwi Hi8, and that is the only device it has been tested on**: 8 inches, 1200x1920, an Intel
Atom x5-Z8300, 2 GB of memory, Arch Linux. It ought to work on other tablets and PCs. If you try one, please open an issue and say how it went.

- Suspend, rotation and brightness depend on how well Linux supports your device. Try *Suspend* once before you rely on it.
- The lock screen keeps people out of the app, not out of the machine: it is no replacement for disk encryption.
- Books with DRM don't open.
- Drawing knows no pen pressure or palm rejection beyond what Xournal++ offers.
- Wi-Fi with a company sign-in (802.1X) has to be set up elsewhere. The Wi-Fi menu needs NetworkManager.
- One screen, and English only.
- After an update of MuPDF, the package has to be built again.

## Made with AI

Most of the code, the tests and this README were written by an AI, Anthropic's Claude, to my requests, and I tried the app out on my own
tablet along the way. Expect rough edges, keep copies of notes that matter to you, and please report what breaks.

## Work on it

```bash
tests/run.sh
```

This builds Quietpage and runs its tests in a container, with Podman or Docker. `tests/servers.sh BOOK.epub` also tries it against real
Audiobookshelf and Jellyfin servers, which it starts and throws away.

[src](src) holds the C++ behind the app, [qml](qml) what you see, and [session](session) the login session.

## Licence

[AGPL-3.0-or-later](LICENSE). See [CREDITS.md](CREDITS.md) for everything Quietpage is built on.
