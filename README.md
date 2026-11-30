# dtheme

**dtheme** is a fast, native C theming engine that builds desktop color palettes **inspired by popular themes** (`vercel-black`, `nord`, `catppuccin`, `tokyo-night`, `gruvbox`, `rose-pine`, `dracula`, `kanagawa`, `everforest`, `one-dark`, or your own custom presets) while blending in a **personal touch from your active wallpaper** using perceptual CAM16/HCT color math.

You control the exact **inspiration strength** (`0.00` = 100% active wallpaper, `1.00` = 100% inspiration preset) globally, by color group (`surfaces`, `text`, `accents`, `semantic`, `ansi`), or per individual color (`background`, `surface`, `primary`, `secondary`, `tertiary`, `error`, `color0`..`color15`).

---

## Features

- **Inspiration Presets + Wallpaper Personal Touch**: Pick any built-in preset (default: `vercel-black`) or define your own in `~/.config/theme/presets/<name>.toml`.
- **Per-Color Inspiration Strength (`0.0` – `1.0`)**: Keep surfaces faithful to your inspiration theme (`surfaces = 1.0`), let accents follow your wallpaper (`accents = 0.0`), or dial any single color (`primary = 0.35`, `background = 0.85`, `color4 = 0.50`) anywhere in between.
- **Perceptual CAM16 / HCT Blending**: Chromatic colors blend along shortest-arc CAM16 hue/chroma/lightness; neutral surfaces blend in gamma-linear sRGB so greys stay clean and artifact-free.
- **Full CLI**: `dtheme init`, `dtheme preset`, `dtheme strength`, `dtheme apply`, `dtheme dark|light|toggle`, `dtheme watch`, `dtheme palette`, `dtheme templates`, `dtheme sync-sddm`.
- **Desktop-Wide Live Sync**: Atomically renders templates and reloads **Quickshell**, **Hyprland**, **Ghostty**, **Firefox** (via the `dtheme` WebExtension + `dtheme-host`), **GTK 3/4**, **Qt 5/6**, **Waybar**, **SwayNC**, **Fuzzel**, **Spotifast** (`dtheme`), **Zapfast** (`dtheme`), **Vicinae** (`dtheme`), **Hyprlock**, and **SDDM**.
- **Self-Updating Watcher**: `dtheme watch` polls active `awww` wallpaper, dark/light mode, and `config.toml` changes, and automatically re-execs when you rebuild and install a newer binary.

---

## Building & Installing

Dependencies: a C11 compiler (`cc`), `make`, `stb` (`pacman -S stb`), and `python3` (for packaging the Firefox `.xpi` and running `dtheme-host`).

```sh
make clean install
```

This builds and installs:
- `~/.local/bin/dtheme` — primary native binary
- `~/.local/bin/dtheme-host` — Firefox native messaging host
- `~/.config/theme/templates/*` — application color templates
- `~/.config/theme/firefox/dtheme.xpi` & `chrome/userChrome.css` — Firefox live theme extension
- `~/.mozilla/native-messaging-hosts/dtheme.json` & `~/.config/mozilla/native-messaging-hosts/dtheme.json`
- `~/.config/theme/config.toml` — initialized via `dtheme init` if not already present

To apply immediately after building or editing templates:

```sh
make reload
# or:
dtheme apply
```

---

## Quick Start

```sh
# 1. Generate a documented config file (defaults to ~/.config/theme/config.toml)
dtheme init -p vercel-black

# 2. Switch inspiration presets at any time
dtheme preset list
dtheme preset set nord
dtheme preset show nord

# 3. Tune inspiration strength globally, by group, or per color (0.0 = wallpaper, 1.0 = preset)
dtheme strength set surfaces 0.90      # mostly Nord surfaces with subtle wallpaper tint
dtheme strength set primary 0.35       # wallpaper accent pulled 35% toward Nord Frost
dtheme strength set background 1.00    # lock background to pure preset value

# 4. Switch dark / light mode
dtheme toggle
dtheme dark
dtheme light

# 5. Apply to a specific wallpaper or current awww wallpaper
dtheme apply
dtheme apply ~/Pictures/Wallpapers/sample.jpg
```

---

## Configuration (`~/.config/theme/config.toml`)

Create a starter config at the default location or a custom path with `dtheme init [--force] [-p <preset>] [PATH]`:

```toml
[theme]
# Built-ins: vercel-black, nord, catppuccin, tokyo-night, gruvbox,
#            rose-pine, dracula, kanagawa, everforest, one-dark
# Or any custom preset in ~/.config/theme/presets/<name>.toml
inspiration = "vercel-black"

# Global fallback inspiration strength (0.00 = wallpaper, 1.00 = preset)
strength = 0.50

[strength]
# Group defaults
surfaces = 1.00    # background, surface, surface_variant, outline, outline_variant
text = 1.00        # foreground, on_surface, on_surface_variant
accents = 0.00     # primary, secondary, tertiary
semantic = 0.65    # error, warning, success
ansi = 0.00        # color0..color15

# Per-color overrides (uncomment or set via `dtheme strength set <key> <val>`)
# background = 1.00
# surface = 0.90
# primary = 0.35
# secondary = 0.25
# tertiary = 0.25
# error = 0.75
# color4 = 0.50

[templates]
firefox    = { template = "firefox-theme.json",    target = "~/.config/theme/firefox/theme.json" }
hypr       = { template = "colors-hyprland.lua",   target = "~/.config/hypr/conf/colors.lua" }
waybar     = { template = "waybar.css",            target = "~/.config/waybar/colors.css" }
ghostty    = { template = "ghostty",               target = "~/.config/ghostty/colors" }
quickshell = { template = "palette.json.template", target = "~/.config/quickshell/palette.json" }
swaync     = { template = "swaync.css",            target = "~/.config/swaync/style.css" }
hyprlock   = { template = "hyprlock.conf",         target = "~/.config/hypr/hyprlock.conf" }
gtk3       = { template = "gtk3.css",              target = "~/.config/gtk-3.0/colors-material.css" }
gtk4       = { template = "gtk4.css",              target = "~/.config/gtk-4.0/colors-material.css" }
qt5ct      = { template = "qtct.conf",             target = "~/.config/qt5ct/colors/MaterialYou.conf" }
qt6ct      = { template = "qtct.conf",             target = "~/.config/qt6ct/colors/MaterialYou.conf" }
spotifast  = { template = "spotifast.json",        target = "~/.config/spotifast/themes/dtheme.json" }
zapfast    = { template = "zapfast.json",          target = "~/.config/zapfast/themes/dtheme.json" }
vicinae    = { template = "vicinae.toml",          target = "~/.local/share/vicinae/themes/dtheme.toml" }
fuzzel     = { template = "fuzzel.ini",            target = "~/.config/fuzzel/fuzzel.ini" }
```

### Custom Presets

Export any built-in preset to `~/.config/theme/presets/` and customize its dark/light hex colors:

```sh
dtheme preset export nord ~/.config/theme/presets/my-nord.toml
dtheme preset set my-nord
```

See [presets/README.md](presets/README.md) for the preset TOML schema.

---

## CLI Reference

| Command | Description |
| --- | --- |
| `dtheme` / `dtheme info` | Show mode, active inspiration preset, strength summary, active wallpaper, paths, and SDDM sync status. |
| `dtheme status` | Print persisted appearance mode (`dark` or `light`). |
| `dtheme dark` / `dtheme light` / `dtheme toggle` | Switch appearance mode, regenerate all templates, notify clients, and flip GTK/portal preferences. |
| `dtheme apply [IMAGE]` | Force re-render all templates for the current `awww` wallpaper (or `IMAGE`). |
| `dtheme watch` | Run the background watcher daemon (polls wallpaper, `state/mode`, and `config.toml`). |
| `dtheme init [--force] [-p NAME] [PATH]` | Create a documented `config.toml` at `~/.config/theme/config.toml` (or `PATH`). |
| `dtheme config [show\|path]` | Print effective inspiration & strength configuration or active config path. |
| `dtheme preset list` | List built-in and custom presets (`*` marks active). |
| `dtheme preset show [NAME]` | Show dark/light palette preview for a preset. |
| `dtheme preset set <NAME>` | Switch the active inspiration preset in `config.toml` and apply immediately. |
| `dtheme preset export <NAME> [OUT]` | Export a preset to TOML for customization. |
| `dtheme strength [list]` | Show effective group and per-color inspiration strengths. |
| `dtheme strength get <KEY>` | Print the effective strength for a group or color key. |
| `dtheme strength set <KEY> <0..1>` | Update a group or individual color strength in `config.toml` and apply immediately. |
| `dtheme strength reset` | Reset `[strength]` in `config.toml` to defaults and apply. |
| `dtheme palette` (`colors`) | Print the active cached semantic palette JSON (`~/.cache/dtheme/colors.json`). |
| `dtheme templates` (`list`) | List registered templates and target paths from `config.toml`. |
| `dtheme sync-sddm [IMAGE]` | Push active wallpaper, palette, avatar, font, and corner radius to `/var/lib/sddm-quickshell`. |
| `dtheme setup` | Initialize `~/.config/theme` directories and default config if missing. |
| `dtheme import-wallust` | Import legacy `~/.config/wallust` templates and config. |
| `dtheme -v` / `dtheme --help` | Print version or CLI usage. |

Global options: `-c, --config <path>`, `-p, --preset <name>`, `--no-notify`.

---

## Firefox `dtheme` WebExtension

`make install` packages `firefox/extension/` into `~/.config/theme/firefox/dtheme.xpi`, installs `~/.local/bin/dtheme-host`, and registers the `dtheme` native messaging host manifest in `~/.mozilla/native-messaging-hosts/dtheme.json` and `~/.config/mozilla/native-messaging-hosts/dtheme.json`.

To enable live Firefox theming:
1. Open `about:addons` in Firefox.
2. Click the gear icon → **Install Add-on From File…** → select `~/.config/theme/firefox/dtheme.xpi`.
3. *(Optional)* Import `~/.config/theme/firefox/chrome/userChrome.css` from your profile's `chrome/userChrome.css`.

Whenever `dtheme` renders `~/.config/theme/firefox/theme.json`, `dtheme-host` detects the write via `inotify` and pushes the new palette live to every Firefox window with no restart.

---

## Quickshell Integration

`~/.config/quickshell/Theme.qml` watches `~/.config/quickshell/palette.json` and `~/.config/theme/state/mode`, invokes `~/.local/bin/dtheme`, and exposes:

```sh
quickshell ipc call theme reload
quickshell ipc call theme toggle
quickshell ipc call theme setMode dark
quickshell ipc call theme setPreset nord
quickshell ipc call theme setStrength primary 0.35
quickshell ipc call theme apply /path/to/wallpaper.jpg
quickshell ipc call theme reapply
```

---

## Directory Layout

```text
~/Projects/dtheme/
├── Makefile                  # Builds dtheme + dtheme.xpi and installs everything
├── README.md                 # Project overview, config, and CLI reference
├── config.example.toml       # Example configuration with inspiration & strength settings
├── src/
│   ├── dtheme.h              # Shared types, presets, strength keys, and API
│   ├── color.c               # CAM16/HCT engine, wallpaper extractor, built-in presets, blending
│   ├── config.c              # TOML config parser/writer, custom preset loader, mode state
│   ├── template.c            # Template engine ({{var | filter}}), dtheme.json snapshot
│   ├── system.c              # Atomic I/O, caching, SDDM sync, client reloader, watcher daemon
│   └── main.c                # CLI entrypoint
├── bin/
│   └── dtheme-host           # Firefox native messaging host (Python stdlib + inotify)
├── firefox/
│   ├── extension/            # Firefox WebExtension source (manifest.json, background.js)
│   └── chrome/userChrome.css # Optional adaptive browser chrome stylesheet
├── presets/
│   └── README.md             # Custom preset TOML format guide
├── templates/                # Application templates (Quickshell, Hyprland, Ghostty, Spotifast, Zapfast, etc.)
├── sddm/                     # SDDM quickshell-lock theme & installer
└── docs/
    └── THEMING.md            # Deep-dive theming guide (color math, filters, adding apps, SDDM)
```

For color math, template tokens/filters, adding new apps, Quickshell component guidelines, and SDDM sync details, see [docs/THEMING.md](docs/THEMING.md).
