# Custom Inspiration Presets

You can create your own inspiration theme presets by placing `<name>.toml` files in `~/.config/theme/presets/`.

## Quick Start

Export any built-in preset as a starting point:

```sh
dtheme preset export nord ~/.config/theme/presets/my-nord.toml
```

Edit any hex values under `[dark]` and `[light]`, then activate it:

```sh
dtheme preset set my-nord
```

## Schema

```toml
[meta]
name = "my-nord"
description = "Personalised Nord inspiration palette"

[dark]
background = "#2e3440"
foreground = "#eceff4"
surface = "#3b4252"
on_surface = "#eceff4"
surface_variant = "#434c5e"
on_surface_variant = "#d8dee9"
outline = "#4c566a"
outline_variant = "#434c5e"
inverse_surface = "#eceff4"
inverse_on_surface = "#2e3440"
primary = "#88c0d0"
secondary = "#81a1c1"
tertiary = "#8fbcbb"
error = "#bf616a"
warning = "#ebcb8b"
success = "#a3be8c"
color0 = "#3b4252"
# ... color1 .. color15

[light]
# Same keys for light mode
```

Any omitted keys gracefully inherit defaults from `vercel-black`.
