# iptsd settings app (prototype)

A small GTK 4 / libadwaita app to change the palm and stylus rejection options of iptsd
without editing `/etc/iptsd.conf` by hand. It is a prototype to explore what a settings
UI for iptsd could look like, not a finished product.

```
iptsd-settings  (GTK 4 / libadwaita, runs as the user)
      |  pkexec
      v
iptsd-settings-helper  (root, validates the values)
      |  writes /etc/iptsd.d/99-settings-app.conf, then restarts iptsd
      v
iptsd
```

## What it does

- Shows `Touchscreen.DisableOnPalm`, `DisableOnPalmHoldoff`, `DisableOnStylus` and
  `DisableOnStylusHoldoff`.
- Shows the values that are currently in effect: `/etc/iptsd.conf`, then `/etc/iptsd.d/*`
  in filename order. Defaults are taken from the commented-out options in `iptsd.conf`, so
  they always match the installed iptsd version.
- Writes only a drop-in (`99-settings-app.conf`), never `iptsd.conf` itself. It is loaded
  last and therefore wins. "Defaults" deletes it again.
- The helper only accepts the four known options and validates every value, so it cannot be
  used to write arbitrary configuration.

## Try it

Requires `python3-gi`, `gir1.2-gtk-4.0`, `gir1.2-adw-1` and polkit (`pkexec`).

```sh
./iptsd-settings
```

Without installing anything, `pkexec` asks for the administrator password for every apply.

To try the UI without touching the system, point it at a copy of the configuration. The
helper refuses `--etc` when running as root.

```sh
mkdir -p /tmp/etc-test && cp /etc/iptsd.conf /tmp/etc-test/
IPTSD_SETTINGS_ETC=/tmp/etc-test ./iptsd-settings
python3 -m unittest -v    # tests for the parsing and the helper
```

`DisableOnPalmHoldoff` and `DisableOnStylusHoldoff` need an iptsd that contains the hold-off
options. Older versions ignore them.

## Known limitations

- **Restart instead of reload:** iptsd reads its configuration at startup, so applying
  restarts the daemon and touch and pen input are gone for a few seconds. On the Surface
  Book 3 the hidraw node changes when iptsd closes the device. The helper therefore stops the
  units and lets udev start them again, and triggers udev itself if that does not happen.
- **Not installable yet:** the helper is run from the source tree through the generic
  `pkexec` rule. A real installation needs the helper in a root-owned directory (it is
  executed as root, including `iptsd_settings_common.py`), a polkit policy with a proper
  message, and a meson install rule for the app and the desktop file.
- **Only the touchscreen options** of the daemon are covered.
- **No translations.**

## Ideas for the next step

- Reload the configuration on `SIGHUP` instead of restarting, so applying is instant.
- Expose the options through a small D-Bus service of iptsd. Then a panel in GNOME Settings
  (gnome-control-center) or KDE System Settings would not need its own helper and could show
  live status.
- Per-user settings instead of a system-wide drop-in.
