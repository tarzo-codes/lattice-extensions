# lattice-extensions

Optional extras for [lattice](https://github.com/tarzo-codes/lattice), a dwm-like Wayland
compositor forked from [dwl](https://codeberg.org/dwl/dwl). lattice works on its own;
everything here is optional.

| Part | What it is |
|---|---|
| `bar/` | [dwlb](https://github.com/kolunmi/dwlb), themed with the Nocturne palette, plus `lattice-status` (volume, battery, clock) |
| `settings/` | **Lattice Settings** (`lattice-settings`) — a GTK4 panel for keybinds, apps, appearance and input, with import/export |
| `session/` | `lattice-session`, which starts lattice with the bar, and the login-screen entry |
| `apps/` | (later) home-made apps: terminal, launcher… |

## Install

Fedora:

```sh
sudo dnf install fcft-devel gtk4-devel libsoup3-devel pixman-devel wayland-devel \
    swaylock brightnessctl playerctl foot wmenu
```

Build lattice first (`~/lattice`, `make install`), then:

```sh
git clone https://github.com/tarzo-codes/lattice-extensions.git
cd lattice-extensions
make install            # installs to ~/.local
make test               # settings core tests
```

Put lattice on the login screen (with the bar):

```sh
sudo install -m 644 ~/.local/share/lattice-extensions/lattice.desktop /usr/share/wayland-sessions/lattice.desktop
```

## KWallet

`lattice-session` unlocks KWallet at login the way Plasma does (`pam_kwallet_init`),
and `make install` adds `~/.local/share/dbus-1/services/org.freedesktop.secrets.service`
so apps asking for the Secret Service get KWallet, not gnome-keyring. Saved logins
(e.g. `gh`, browsers using libsecret) then work the same in lattice and Plasma.

## Lattice Settings

Press **Super+I** in lattice, or run `lattice-settings`.

- Settings live in `~/.config/lattice/lattice.conf` (plain INI, safe to edit by hand).
- **Apply** rewrites only the marked sections of `~/lattice/config.h`
  (`/* lattice-settings:begin … */` … `end`), keeps `config.h.bak`, rebuilds and
  installs lattice. Log out and back in to use the new build. If the build fails,
  the old `config.h` is put back and the build log is shown.
- Everything outside the marked sections (rules, layouts, monitor rules, patches) is
  yours and is never touched. If you edit inside a marked section by hand, Apply asks
  before overwriting it.
- **Import / Export:** export everything or just keybinds + apps to a `.conf` file;
  import a file or an `https://` link (e.g. a raw GitHub file). You see every change and
  pick what to keep; nothing is run. Machine-specific paths (`[lattice]`) are never imported.

### lattice.conf

```ini
[lattice]
source=~/lattice            # where your lattice checkout is

[apps]
terminal=foot
browser=firefox

[keybinds]
Super+Return=spawn:terminal
Super+q=killclient
Super+Alt+3=tag:3
Super+x=exec:grim -g "$(slurp)" - | wl-copy
```

Keys: `Super`, `Ctrl`, `Alt`, `Shift` + an xkb key name (`a`, `Return`, `space`,
`comma`, `F1`, `XF86AudioMute`…). Actions: `spawn:<app>`, `exec:<command>`,
`view:<1-9|all>`, `tag:…`, `toggleview:…`, `toggletag:…`, `focusstack:±1`,
`incnmaster:±1`, `setmfact:±0.05`, `zoom`, `killclient`, `togglefloating`,
`togglefullscreen`, `togglemonocle`, `focusmon:left|right`, `tagmon:left|right`,
`chvt:<1-12>`, `quit`.

## Default keybinds (end4-style)

| Keys | Action |
|---|---|
| Super+Enter, Super+T, Ctrl+Alt+T | terminal |
| Super+Space | app launcher |
| Super+E / Super+W / Super+I | file manager / browser / Lattice Settings |
| Super+Q | close window |
| Super+1…9 | go to tag |
| Super+Alt+1…9 | send window to tag |
| Super+Ctrl+1…9 | also show tag |
| Super+0 / Super+Alt+0 | show all tags / window on all tags |
| Super+arrows | focus previous / next window |
| Super+Shift+Up | swap with main window |
| Super+; / Super+' | shrink / grow main area |
| Super+Alt+Space | float / tile |
| Super+F / Super+D | fullscreen / maximize (monocle) |
| Super+, / Super+. | focus other monitor (Shift: move window there) |
| Super+L / Super+Shift+L | lock / suspend |
| Ctrl+Alt+Delete | log out of lattice |
| Super+drag | move (left button) / resize (right button) |
| media, volume, brightness keys | as on any desktop |

## Updating dwlb

`bar/` is a copy of dwlb's tree. To pull upstream changes:

```sh
git remote add upstream-dwlb https://github.com/kolunmi/dwlb.git   # once
git fetch upstream-dwlb
git merge -s subtree upstream-dwlb/main
```

## License

GPL-3.0-or-later (same as dwl and dwlb).
