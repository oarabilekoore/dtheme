# dtheme Theming Guide

This guide documents how **dtheme** generates inspiration-driven adaptive color palettes and synchronizes surfaces, accents, typography, and live themes across **Hyprland**, **Quickshell**, **SDDM**, **GTK3/GTK4**, **Qt5/Qt6**, **Ghostty**, **Firefox**, **Spotifast**, **Zapfast**, **Vicinae**, and companion apps.

For CLI commands, installation, and repository layout, see [README.md](../README.md).

---

## 1. Design System: Inspiration + Wallpaper Adaptation

The theme engine (`src/color.c`) combines **named inspiration theme presets** with **perceptual CAM16/HCT wallpaper extraction**:

### 1.1 Built-in Inspiration Presets

Every preset ships with both **dark** and **light** palettes (`background`, `foreground`, `surface`, `on_surface`, `surface_variant`, `on_surface_variant`, `outline`, `outline_variant`, `inverse_surface`, `inverse_on_surface`, `primary`, `secondary`, `tertiary`, `error`, `warning`, `success`, and `color0`–`color15`):

- `vercel-black` *(default)* — Pitch-black `#050505` / `#0a0a0a` / `#141414` dark and `#fafafa` / `#ffffff` light surfaces.
- `nord` — Polar Night, Snow Storm, Frost, and Aurora.
- `catppuccin` — Mocha (dark) and Latte (light).
- `tokyo-night` — Tokyo Night (dark) and Tokyo Day (light).
- `gruvbox` — Warm retro Gruvbox Dark & Light.
- `rose-pine` — Rose Pine Main (dark) and Dawn (light).
- `dracula` — Dracula (dark) and Alucard (light).
- `kanagawa` — Kanagawa Wave (dark) and Lotus (light).
- `everforest` — Everforest Dark & Light.
- `one-dark` — Atom One Dark & One Light.

You can also add custom presets as `~/.config/theme/presets/<name>.toml` (use `dtheme preset export <name>` to scaffold one).

### 1.2 Wallpaper Extraction

1. The active wallpaper is downsampled to `64×64` via `stb_image`, quantized in 15-bit RGB, and scored in **CAM16** hue/chroma space.
2. Up to three distinct hues (separated by `>= 28°`) become the wallpaper's `primary`, `secondary`, and `tertiary` accents.
3. Each wallpaper accent is solved near its **sRGB chroma cusp** (`adaptive_accent_solve`) so accents stay deep and rich instead of washing out into chalky pastels.
4. **Monochrome detection**: If less than `1.5%` of the wallpaper has chromatic pixels (`chroma >= 8`), the wallpaper falls back to crisp monochrome accents.

### 1.3 Per-Color Inspiration Strength (`0.00` – `1.00`)

Every color in the final palette is blended between its **wallpaper-derived value (`0.00`)** and the **inspiration preset value (`1.00`)**:

| Category | Keys | Blending Method |
| --- | --- | --- |
| **Surfaces** | `background`, `surface`, `surface_variant`, `outline`, `outline_variant` | Gamma-correct linear sRGB mix between a wallpaper-tinted neutral (at the preset's tonal lightness) and the preset surface. At `1.00`, neutral ladders stay 100% pure (e.g., `#050505` for `vercel-black`, `#2e3440` for `nord`). |
| **Text** | `foreground` (`on_background`), `on_surface`, `on_surface_variant` | Gamma-correct linear sRGB mix preserving high contrast. |
| **Accents** | `primary`, `secondary`, `tertiary` | Perceptual **CAM16/HCT** shortest-arc hue, chroma, and lightness interpolation between the wallpaper cusp accent and the preset accent. Containers (`*_container`) and `on_*` contrast tokens (`L* >= 62` threshold) are solved from the final blended accent. |
| **Semantic** | `error`, `warning`, `success` | Hue-harmonized toward the wallpaper dominant hue with rotation capped at `(1 - strength) * 24°`, preserving unmistakable red/yellow/green semantics while feeling cohesive. |
| **ANSI** | `color0` – `color15` | Neutral slots (`0, 7, 8, 15`) blend in linear sRGB; chromatic slots blend perceptually in CAM16/HCT. |

Resolution precedence for any color key:
1. Explicit per-color override in `[strength]` (e.g., `primary = 0.35`, `background = 0.85`, `color4 = 0.50`)
2. Group default in `[strength]` (`surfaces`, `text`, `accents`, `semantic`, `ansi`)
3. Global fallback `strength` in `[theme]`
4. Built-in defaults (`surfaces=1.00`, `text=1.00`, `accents=0.00`, `semantic=0.65`, `ansi=0.00`)

---

## 2. Template Engine Reference

Templates live in `~/.config/theme/templates/` and are registered in `~/.config/theme/config.toml` under `[templates]`:

```toml
[templates]
my_app = { template = "my-app.conf", target = "~/.config/my-app/colors.conf" }
```

Paths starting with `~/` expand to `$HOME/`. Every rendered file is written atomically via temp file + `rename()`.

### 2.1 Available Variables (`{{name}}`)

#### Core Surfaces & Text

| Variable | Role |
| --- | --- |
| `background` | Deepest canvas / root backdrop |
| `foreground` / `on_background` | Primary text on `background` |
| `surface` | Panels, popups, cards, bars |
| `on_surface` | High-emphasis text on `surface` |
| `surface_variant` | Elevated controls, inputs, hover fills |
| `on_surface_variant` | Secondary / muted labels and icons |
| `outline` | Strong borders and inactive dividers |
| `outline_variant` | Hairline 1px borders and separators |
| `inverse_surface` | Inverted tooltips / badges |
| `inverse_on_surface` | Text on `inverse_surface` |
| `shadow` / `scrim` | Drop shadows and modal scrims |

#### Accents & Semantic Roles

| Role Group | Variables |
| --- | --- |
| Primary | `primary` (also `cursor`), `on_primary`, `primary_container`, `on_primary_container`, `inverse_primary` |
| Secondary | `secondary`, `on_secondary`, `secondary_container`, `on_secondary_container` |
| Tertiary | `tertiary`, `on_tertiary`, `tertiary_container`, `on_tertiary_container` |
| Error | `error`, `on_error`, `error_container`, `on_error_container` |
| Warning | `warning`, `on_warning`, `warning_container`, `on_warning_container` |
| Success | `success`, `on_success`, `success_container`, `on_success_container` |

#### Terminal ANSI Palette & Metadata

| Variable | Meaning |
| --- | --- |
| `color0` – `color15` | 16-color inspiration-blended ANSI palette |
| `mode` / `base` | Current appearance mode: `"dark"` or `"light"` |
| `inspiration` / `preset` | Active inspiration preset name (e.g., `"vercel-black"`, `"nord"`) |
| `wallpaper` | Absolute path of the active wallpaper image |
| `#rrggbb` | Hex literal usable as the base of a filter expression |

### 2.2 Template Filters (`{{var | filter}}`)

Filters chain left-to-right with `|`:

| Filter | Example | Output |
| --- | --- | --- |
| `strip` | `{{primary \| strip}}` | Strips leading `#` (`458e3b`) — ideal for Hyprland `0xff...` or Fuzzel `...ff` |
| `lighten(t)` | `{{background \| lighten(0.05)}}` | Linearly mixes `t` (`0.0..1.0`) toward `#ffffff` |
| `darken(t)` | `{{primary \| darken(0.20)}}` | Linearly mixes `t` (`0.0..1.0`) toward `#000000` |
| `blend(other, t)` | `{{surface \| blend(primary, 0.12)}}` | Mixes `t` (`0.0..1.0`, default `0.5`) toward another variable or `#hex` |

---

## 3. Registered Applications & Reload Mechanisms

Run `dtheme templates` at any time for the live list.

| Target | Template | Output File | Live Reload |
| --- | --- | --- | --- |
| **Quickshell** | `palette.json.template` | `~/.config/quickshell/palette.json` | `FileView` watch + `quickshell ipc call theme reload` |
| **Hyprland** | `colors-hyprland.lua` | `~/.config/hypr/conf/colors.lua` | `hyprctl reload` |
| **Ghostty** | `ghostty` | `~/.config/ghostty/colors` | `SIGUSR2` sent to every `ghostty` PID |
| **Firefox** | `firefox-theme.json` | `~/.config/theme/firefox/theme.json` | `dtheme` WebExtension + `dtheme-host` (`inotify`) |
| **GTK 3 / 4** | `gtk3.css`, `gtk4.css` | `~/.config/gtk-{3,4}.0/colors-material.css` | GSettings `gtk-theme` + `color-scheme` (applied last) |
| **Qt 5 / 6** | `qtct.conf` | `~/.config/qt{5,6}ct/colors/MaterialYou.conf` | Read on Qt app startup / palette reload |
| **Waybar** | `waybar.css` | `~/.config/waybar/colors.css` | In-place touch for GIO watcher |
| **SwayNC** | `swaync.css` | `~/.config/swaync/style.css` | CSS file watch |
| **Fuzzel** | `fuzzel.ini` | `~/.config/fuzzel/fuzzel.ini` | Loaded on each invocation |
| **Spotifast** | `spotifast.json` | `~/.config/spotifast/themes/dtheme.json` | `spotifast reload-themes` |
| **Zapfast** | `zapfast.json` | `~/.config/zapfast/themes/dtheme.json` | File watch (`dtheme` custom theme) |
| **Vicinae** | `vicinae.toml` | `~/.local/share/vicinae/themes/dtheme.toml` | `vicinae theme set dtheme` |
| **Hyprlock** | `hyprlock.conf` | `~/.config/hypr/hyprlock.conf` | Fallback locker config |
| **SDDM** | Built-in `sync_sddm_assets()` | `/var/lib/sddm-quickshell/{theme.conf,wallpaper,face}` | Synced on every apply & via `dtheme sync-sddm` |

---

## 4. Runtime Pipeline & Order of Operations

When `dtheme` applies a theme (under exclusive lock `~/.cache/dtheme/apply.lock`), it runs in strict order:

1. **Compute Cache Key**: Hash `(version, wallpaper path, mtime, size, mode, preset name + mtime, all 30 effective per-color strengths)` and check `~/.cache/dtheme/colors.json`.
2. **Extract & Solve Palette** (on cache miss): Extract wallpaper hue clusters in CAM16/HCT and blend each role against the active inspiration preset according to its configured strength.
3. **Render All Templates Atomically**: Write every entry in `[templates]` via temp file + `rename()`.
4. **Sync SDDM Assets**: If `/var/lib/sddm-quickshell` is writable, atomically update `wallpaper`, `face`, and `theme.conf`.
5. **Notify Running Clients**: Waybar, Ghostty, Quickshell, Hyprland, Spotifast, and Vicinae; Firefox updates live via `dtheme-host`.
6. **Flip GSettings LAST**: `gsettings set org.gnome.desktop.interface gtk-theme ...` followed by `color-scheme`. Running GSettings last prevents GTK from reloading stale CSS before templates finish writing.

---

## 5. How to Add a New Themed App

1. Create a template in `~/.config/theme/templates/my-app.conf`:
   ```ini
   [colors]
   background = {{background}}
   surface = {{surface}}
   foreground = {{foreground}}
   accent = {{primary}}
   accent_raw = {{primary | strip}}
   border = {{outline_variant}}
   ```
2. Register it in `~/.config/theme/config.toml` under `[templates]`:
   ```toml
   my_app = { template = "my-app.conf", target = "~/.config/my-app/theme.conf" }
   ```
3. Include it in the app's config and test with:
   ```sh
   dtheme apply
   dtheme templates
   ```
4. *(Optional)* If the app requires an explicit reload signal or CLI call, add it to `notify_clients()` in `~/Projects/dtheme/src/system.c` and run `make -C ~/Projects/dtheme install`.

---

## 6. Quickshell Theming (`Theme.qml` & `Config.qml`)

Quickshell components bind to two singletons:

- **`Theme`** (`~/.config/quickshell/Theme.qml`):
  - Exposes every color token (`Theme.background`, `Theme.surface`, `Theme.surface_variant`, `Theme.foreground`, `Theme.on_surface`, `Theme.on_surface_variant`, `Theme.primary`, `Theme.on_primary`, `Theme.secondary`, `Theme.outline`, `Theme.outline_variant`, `Theme.error`, `Theme.warning`, `Theme.success`, `Theme.color0`–`Theme.color15`).
  - Tracks `Theme.mode`, `Theme.isDark`, and `Theme.inspiration`.
  - Exposes `Theme.alpha(color, opacity)`, `Theme.toggleMode()`, `Theme.setMode(m)`, `Theme.setPreset(name)`, `Theme.setStrength(key, value)`, `Theme.applyWallpaper(path)`, and `Theme.reapply()`.
- **`Config`** (`~/.config/quickshell/Config.qml`):
  - Controls `fontFamily`, `fontScale`, `cornerRadius`, `barHeight`, `barMargin`, `barTransparent`, and `barSmartContrast`.

---

## 7. SDDM Lockscreen Sync

The custom SDDM theme (`quickshell-lock` in `sddm/quickshell-lock/`, installed to `/usr/share/sddm/themes/quickshell-lock/`) mirrors live assets into `/var/lib/sddm-quickshell/` (mode `2775`, group `wheel`, files `0644`):

- `/var/lib/sddm-quickshell/wallpaper` — current active wallpaper image
- `/var/lib/sddm-quickshell/face` — copy of `~/.face` avatar if present
- `/var/lib/sddm-quickshell/theme.conf` — active palette colors, `mode`, `inspiration`, `fontFamily`, and `cornerRadius`

Run `dtheme sync-sddm` after changing Quickshell typography or corner radius to sync immediately.
