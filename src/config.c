#include "dtheme.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

DthemePaths g_paths;

// ============================================================================
// 1. PATHS & STRING HELPERS
// ============================================================================

void init_paths(const char *config_override) {
    memset(&g_paths, 0, sizeof(g_paths));
    const char *h = getenv("HOME");
    if (!h || !h[0]) h = "/tmp";
    snprintf(g_paths.home, sizeof(g_paths.home), "%s", h);

    const char *dir_env = getenv("DTHEME_DIR");
    if (dir_env && dir_env[0]) {
        snprintf(g_paths.theme_dir, sizeof(g_paths.theme_dir), "%s", dir_env);
    } else {
        snprintf(g_paths.theme_dir, sizeof(g_paths.theme_dir), "%s/.config/theme", g_paths.home);
    }

    snprintf(g_paths.cache_dir, sizeof(g_paths.cache_dir), "%s/.cache/dtheme", g_paths.home);
    snprintf(g_paths.cache_file, sizeof(g_paths.cache_file), "%s/colors.json", g_paths.cache_dir);
    snprintf(g_paths.apply_lock, sizeof(g_paths.apply_lock), "%s/apply.lock", g_paths.cache_dir);
    snprintf(g_paths.watch_lock, sizeof(g_paths.watch_lock), "%s/watch.lock", g_paths.cache_dir);

    snprintf(g_paths.mode_file, sizeof(g_paths.mode_file), "%s/state/mode", g_paths.theme_dir);
    snprintf(g_paths.legacy_mode_file, sizeof(g_paths.legacy_mode_file), "%s/.config/hypr/theme-mode", g_paths.home);
    snprintf(g_paths.templates_dir, sizeof(g_paths.templates_dir), "%s/templates", g_paths.theme_dir);
    snprintf(g_paths.themes_dir, sizeof(g_paths.themes_dir), "%s/themes", g_paths.theme_dir);
    snprintf(g_paths.presets_dir, sizeof(g_paths.presets_dir), "%s/presets", g_paths.theme_dir);
    snprintf(g_paths.wallust_config, sizeof(g_paths.wallust_config), "%s/.config/wallust/wallust.toml", g_paths.home);
    snprintf(g_paths.wallust_templates_dir, sizeof(g_paths.wallust_templates_dir), "%s/.config/wallust/templates", g_paths.home);

    const char *cfg_env = getenv("DTHEME_CONFIG");
    if (config_override && config_override[0]) {
        if (config_override[0] == '~' && config_override[1] == '/') {
            snprintf(g_paths.config_file, sizeof(g_paths.config_file), "%s/%s", g_paths.home, config_override + 2);
        } else {
            snprintf(g_paths.config_file, sizeof(g_paths.config_file), "%s", config_override);
        }
    } else if (cfg_env && cfg_env[0]) {
        snprintf(g_paths.config_file, sizeof(g_paths.config_file), "%s", cfg_env);
    } else {
        snprintf(g_paths.config_file, sizeof(g_paths.config_file), "%s/config.toml", g_paths.theme_dir);
    }
}

char *trim_ws(char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
    return s;
}

static void strip_inline_comment(char *s) {
    bool in_dq = false, in_sq = false;
    for (char *p = s; *p; p++) {
        if (*p == '"' && !in_sq) in_dq = !in_dq;
        else if (*p == '\'' && !in_dq) in_sq = !in_sq;
        else if (*p == '#' && !in_dq && !in_sq) {
            *p = '\0';
            break;
        }
    }
}

static bool parse_toml_value_str(const char *rhs, char *out, size_t out_sz) {
    while (*rhs == ' ' || *rhs == '\t') rhs++;
    if (*rhs == '"' || *rhs == '\'') {
        char q = *rhs++;
        const char *end = strchr(rhs, q);
        if (!end) return false;
        size_t len = (size_t)(end - rhs);
        if (len >= out_sz) len = out_sz - 1;
        memcpy(out, rhs, len);
        out[len] = '\0';
        return true;
    }
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s", rhs);
    strip_inline_comment(tmp);
    char *t = trim_ws(tmp);
    if (!t[0]) return false;
    snprintf(out, out_sz, "%s", t);
    return true;
}

static bool parse_toml_value_double(const char *rhs, double *out) {
    char tmp[128];
    snprintf(tmp, sizeof(tmp), "%s", rhs);
    strip_inline_comment(tmp);
    char *t = trim_ws(tmp);
    if (!t[0]) return false;
    char *end = NULL;
    double v = strtod(t, &end);
    if (end == t) return false;
    *out = clamp_d(v, 0.0, 1.0);
    return true;
}

// ============================================================================
// 2. STRENGTH KEYS & RESOLUTION
// ============================================================================

static const char *const k_strength_names[STRENGTH_KEY_COUNT] = {
    [STRENGTH_BACKGROUND]         = "background",
    [STRENGTH_FOREGROUND]         = "foreground",
    [STRENGTH_SURFACE]            = "surface",
    [STRENGTH_ON_SURFACE]         = "on_surface",
    [STRENGTH_SURFACE_VARIANT]    = "surface_variant",
    [STRENGTH_ON_SURFACE_VARIANT] = "on_surface_variant",
    [STRENGTH_OUTLINE]            = "outline",
    [STRENGTH_OUTLINE_VARIANT]    = "outline_variant",
    [STRENGTH_PRIMARY]            = "primary",
    [STRENGTH_SECONDARY]          = "secondary",
    [STRENGTH_TERTIARY]           = "tertiary",
    [STRENGTH_ERROR]              = "error",
    [STRENGTH_WARNING]            = "warning",
    [STRENGTH_SUCCESS]            = "success",
    [STRENGTH_COLOR0]             = "color0",
    [STRENGTH_COLOR1]             = "color1",
    [STRENGTH_COLOR2]             = "color2",
    [STRENGTH_COLOR3]             = "color3",
    [STRENGTH_COLOR4]             = "color4",
    [STRENGTH_COLOR5]             = "color5",
    [STRENGTH_COLOR6]             = "color6",
    [STRENGTH_COLOR7]             = "color7",
    [STRENGTH_COLOR8]             = "color8",
    [STRENGTH_COLOR9]             = "color9",
    [STRENGTH_COLOR10]            = "color10",
    [STRENGTH_COLOR11]            = "color11",
    [STRENGTH_COLOR12]            = "color12",
    [STRENGTH_COLOR13]            = "color13",
    [STRENGTH_COLOR14]            = "color14",
    [STRENGTH_COLOR15]            = "color15",
};

const char *strength_key_name(StrengthKey k) {
    if (k < 0 || k >= STRENGTH_KEY_COUNT) return "unknown";
    return k_strength_names[k];
}

int strength_key_from_name(const char *name) {
    if (!name || !name[0]) return -1;
    if (strcasecmp(name, "on_background") == 0) return STRENGTH_FOREGROUND;
    for (int i = 0; i < STRENGTH_KEY_COUNT; i++) {
        if (strcasecmp(name, k_strength_names[i]) == 0) return i;
    }
    return -1;
}

static bool is_group_name(const char *name) {
    return strcasecmp(name, "global") == 0 ||
           strcasecmp(name, "all") == 0 ||
           strcasecmp(name, "surfaces") == 0 ||
           strcasecmp(name, "text") == 0 ||
           strcasecmp(name, "accents") == 0 ||
           strcasecmp(name, "semantic") == 0 ||
           strcasecmp(name, "ansi") == 0;
}

void config_set_defaults(DthemeConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->inspiration, sizeof(cfg->inspiration), "vercel-black");
    cfg->global_strength = 0.50;
    cfg->has_global      = false;
    cfg->surfaces        = 1.00;
    cfg->has_surfaces    = false;
    cfg->text            = 1.00;
    cfg->has_text        = false;
    cfg->accents         = 0.00;
    cfg->has_accents     = false;
    cfg->semantic        = 0.65;
    cfg->has_semantic    = false;
    cfg->ansi            = 0.00;
    cfg->has_ansi        = false;
    for (int i = 0; i < STRENGTH_KEY_COUNT; i++) {
        cfg->per_color[i] = -1.0;
    }
}

double effective_strength(const DthemeConfig *cfg, StrengthKey k) {
    if (k >= 0 && k < STRENGTH_KEY_COUNT && cfg->per_color[k] >= 0.0) {
        return clamp_d(cfg->per_color[k], 0.0, 1.0);
    }

    switch (k) {
        case STRENGTH_BACKGROUND:
        case STRENGTH_SURFACE:
        case STRENGTH_SURFACE_VARIANT:
        case STRENGTH_OUTLINE:
        case STRENGTH_OUTLINE_VARIANT:
            if (cfg->has_surfaces) return cfg->surfaces;
            return cfg->has_global ? cfg->global_strength : 1.00;

        case STRENGTH_FOREGROUND:
        case STRENGTH_ON_SURFACE:
        case STRENGTH_ON_SURFACE_VARIANT:
            if (cfg->has_text) return cfg->text;
            return cfg->has_global ? cfg->global_strength : 1.00;

        case STRENGTH_PRIMARY:
        case STRENGTH_SECONDARY:
        case STRENGTH_TERTIARY:
            if (cfg->has_accents) return cfg->accents;
            return cfg->has_global ? cfg->global_strength : 0.00;

        case STRENGTH_ERROR:
        case STRENGTH_WARNING:
        case STRENGTH_SUCCESS:
            if (cfg->has_semantic) return cfg->semantic;
            return cfg->has_global ? cfg->global_strength : 0.65;

        default: // STRENGTH_COLOR0 .. STRENGTH_COLOR15
            if (cfg->has_ansi) return cfg->ansi;
            return cfg->has_global ? cfg->global_strength : 0.00;
    }
}

// ============================================================================
// 3. LOAD / WRITE / MUTATE CONFIG.TOML
// ============================================================================

bool load_config(DthemeConfig *cfg) {
    config_set_defaults(cfg);
    char *txt = read_file_str(g_paths.config_file);
    if (!txt) return false;

    enum { SEC_NONE, SEC_THEME, SEC_STRENGTH, SEC_OTHER } sec = SEC_NONE;
    char *saveptr = NULL;
    for (char *line = strtok_r(txt, "\n", &saveptr); line; line = strtok_r(NULL, "\n", &saveptr)) {
        char *t = trim_ws(line);
        if (!t[0] || t[0] == '#') continue;

        if (t[0] == '[') {
            if (strncmp(t, "[theme]", 7) == 0) sec = SEC_THEME;
            else if (strncmp(t, "[strength]", 10) == 0 ||
                     strncmp(t, "[inspiration.strength]", 22) == 0) sec = SEC_STRENGTH;
            else sec = SEC_OTHER;
            continue;
        }

        char *eq = strchr(t, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = trim_ws(t);
        char *val = trim_ws(eq + 1);

        if (sec == SEC_THEME) {
            if (strcasecmp(key, "inspiration") == 0 || strcasecmp(key, "preset") == 0 || strcasecmp(key, "base") == 0) {
                char vstr[DTHEME_MAX_PRESET_NAME] = {0};
                if (parse_toml_value_str(val, vstr, sizeof(vstr)) && vstr[0]) {
                    snprintf(cfg->inspiration, sizeof(cfg->inspiration), "%s", vstr);
                }
            } else if (strcasecmp(key, "strength") == 0 || strcasecmp(key, "inspiration_strength") == 0) {
                double d = 0.0;
                if (parse_toml_value_double(val, &d)) {
                    cfg->global_strength = d;
                    cfg->has_global = true;
                }
            }
        } else if (sec == SEC_STRENGTH) {
            double d = 0.0;
            if (!parse_toml_value_double(val, &d)) continue;

            if (strcasecmp(key, "global") == 0 || strcasecmp(key, "all") == 0) {
                cfg->global_strength = d;
                cfg->has_global = true;
            } else if (strcasecmp(key, "surfaces") == 0) {
                cfg->surfaces = d;
                cfg->has_surfaces = true;
            } else if (strcasecmp(key, "text") == 0) {
                cfg->text = d;
                cfg->has_text = true;
            } else if (strcasecmp(key, "accents") == 0) {
                cfg->accents = d;
                cfg->has_accents = true;
            } else if (strcasecmp(key, "semantic") == 0) {
                cfg->semantic = d;
                cfg->has_semantic = true;
            } else if (strcasecmp(key, "ansi") == 0) {
                cfg->ansi = d;
                cfg->has_ansi = true;
            } else {
                int idx = strength_key_from_name(key);
                if (idx >= 0 && idx < STRENGTH_KEY_COUNT) {
                    cfg->per_color[idx] = d;
                }
            }
        }
    }

    free(txt);
    return true;
}

bool write_default_config(const char *path, const char *inspiration, bool force) {
    if (!force && access(path, F_OK) == 0) {
        return false;
    }
    const char *insp = (inspiration && inspiration[0]) ? inspiration : "vercel-black";

    char buf[4096];
    snprintf(buf, sizeof(buf),
        "# dtheme configuration file\n"
        "# Regenerate defaults with: dtheme init --force\n"
        "\n"
        "[theme]\n"
        "# Inspiration theme preset (built-in or ~/.config/theme/presets/<name>.toml)\n"
        "# Built-ins: vercel-black, nord, catppuccin, tokyo-night, gruvbox,\n"
        "#            rose-pine, dracula, kanagawa, everforest, one-dark\n"
        "inspiration = \"%s\"\n"
        "\n"
        "# Global fallback inspiration strength (0.0 = 100%% wallpaper, 1.0 = 100%% preset)\n"
        "strength = 0.50\n"
        "\n"
        "[strength]\n"
        "# Group defaults (0.0 = pure wallpaper, 1.0 = pure inspiration preset)\n"
        "surfaces = 1.00\n"
        "text = 1.00\n"
        "accents = 0.00\n"
        "semantic = 0.65\n"
        "ansi = 0.00\n"
        "\n"
        "# Per-color inspiration strength overrides (uncomment or edit any color):\n"
        "# background = 1.00\n"
        "# foreground = 1.00\n"
        "# surface = 1.00\n"
        "# on_surface = 1.00\n"
        "# surface_variant = 1.00\n"
        "# on_surface_variant = 1.00\n"
        "# outline = 1.00\n"
        "# outline_variant = 1.00\n"
        "# primary = 0.00\n"
        "# secondary = 0.00\n"
        "# tertiary = 0.00\n"
        "# error = 0.65\n"
        "# warning = 0.65\n"
        "# success = 0.65\n"
        "# color0 = 1.00\n"
        "# color4 = 0.25\n"
        "\n"
        "[templates]\n"
        "firefox = { template = \"firefox-theme.json\", target = \"~/.config/theme/firefox/theme.json\" }\n"
        "hypr = { template = \"colors-hyprland.lua\", target = \"~/.config/hypr/conf/colors.lua\" }\n"
        "waybar = { template = \"waybar.css\", target = \"~/.config/waybar/colors.css\" }\n"
        "ghostty = { template = \"ghostty\", target = \"~/.config/ghostty/colors\" }\n"
        "quickshell = { template = \"palette.json.template\", target = \"~/.config/quickshell/palette.json\" }\n"
        "swaync = { template = \"swaync.css\", target = \"~/.config/swaync/style.css\" }\n"
        "hyprlock = { template = \"hyprlock.conf\", target = \"~/.config/hypr/hyprlock.conf\" }\n"
        "gtk3 = { template = \"gtk3.css\", target = \"~/.config/gtk-3.0/colors-material.css\" }\n"
        "gtk4 = { template = \"gtk4.css\", target = \"~/.config/gtk-4.0/colors-material.css\" }\n"
        "qt5ct = { template = \"qtct.conf\", target = \"~/.config/qt5ct/colors/MaterialYou.conf\" }\n"
        "qt6ct = { template = \"qtct.conf\", target = \"~/.config/qt6ct/colors/MaterialYou.conf\" }\n"
        "spotifast = { template = \"spotifast.json\", target = \"~/.config/spotifast/themes/dtheme.json\" }\n"
        "zapfast = { template = \"zapfast.json\", target = \"~/.config/zapfast/themes/dtheme.json\" }\n"
        "vicinae = { template = \"vicinae.toml\", target = \"~/.local/share/vicinae/themes/dtheme.toml\" }\n"
        "fuzzel = { template = \"fuzzel.ini\", target = \"~/.config/fuzzel/fuzzel.ini\" }\n",
        insp);

    return atomic_write(path, buf);
}

// Update or insert a `key = value_line` entry inside `[section_name]` of config.toml,
// preserving all other sections, templates, and comments.
static bool upsert_toml_key(const char *section_name, const char *key, const char *val_str) {
    if (access(g_paths.config_file, R_OK) != 0) {
        write_default_config(g_paths.config_file, "vercel-black", false);
    }

    char *orig = read_file_str(g_paths.config_file);
    if (!orig) return false;

    size_t cap = strlen(orig) + 512;
    char *out = malloc(cap);
    if (!out) { free(orig); return false; }
    out[0] = '\0';

    char sec_header[128];
    snprintf(sec_header, sizeof(sec_header), "[%s]", section_name);

    bool in_target = false;
    bool seen_section = false;
    bool replaced = false;

    char *p = orig;
    while (*p) {
        char *nl = strchr(p, '\n');
        size_t llen = nl ? (size_t)(nl - p) : strlen(p);
        char line[1024];
        size_t copy_len = llen < sizeof(line) - 1 ? llen : sizeof(line) - 1;
        memcpy(line, p, copy_len);
        line[copy_len] = '\0';

        char check[1024];
        strcpy(check, line);
        char *t = trim_ws(check);

        if (t[0] == '[') {
            // If we are leaving the target section without having replaced the key, append it now.
            if (in_target && !replaced) {
                char ins[256];
                snprintf(ins, sizeof(ins), "%s = %s\n", key, val_str);
                strcat(out, ins);
                replaced = true;
            }
            in_target = (strcmp(t, sec_header) == 0);
            if (in_target) seen_section = true;
            strcat(out, line);
            strcat(out, "\n");
        } else if (in_target && t[0] != '#' && t[0] != '\0') {
            char *eq = strchr(t, '=');
            if (eq) {
                *eq = '\0';
                char *k = trim_ws(t);
                if (strcasecmp(k, key) == 0) {
                    char ins[256];
                    snprintf(ins, sizeof(ins), "%s = %s\n", key, val_str);
                    strcat(out, ins);
                    replaced = true;
                    p = nl ? (nl + 1) : (p + llen);
                    continue;
                }
            }
            strcat(out, line);
            strcat(out, "\n");
        } else {
            strcat(out, line);
            strcat(out, "\n");
        }

        p = nl ? (nl + 1) : (p + llen);
    }

    if (in_target && !replaced) {
        char ins[256];
        snprintf(ins, sizeof(ins), "%s = %s\n", key, val_str);
        strcat(out, ins);
        replaced = true;
    }

    if (!seen_section && !replaced) {
        // Prepend section cleanly before [templates] or at top
        char *prefix = malloc(strlen(out) + 256);
        if (prefix) {
            snprintf(prefix, strlen(out) + 256, "%s\n%s = %s\n\n%s",
                     sec_header, key, val_str, out);
            free(out);
            out = prefix;
        }
    }

    bool ok = atomic_write(g_paths.config_file, out);
    free(out);
    free(orig);
    return ok;
}

bool config_set_inspiration(const char *preset_name) {
    InspirationPreset p;
    if (!resolve_preset(preset_name, &p)) {
        fprintf(stderr, "[dtheme] Unknown inspiration preset: '%s'. Run `dtheme preset list` to see available presets.\n", preset_name);
        return false;
    }
    char quoted[128];
    snprintf(quoted, sizeof(quoted), "\"%s\"", p.name);
    return upsert_toml_key("theme", "inspiration", quoted);
}

bool config_set_strength(const char *key, double val) {
    val = clamp_d(val, 0.0, 1.0);
    char vstr[32];
    snprintf(vstr, sizeof(vstr), "%.2f", val);

    if (strcasecmp(key, "global") == 0 || strcasecmp(key, "all") == 0) {
        return upsert_toml_key("theme", "strength", vstr);
    }

    if (is_group_name(key)) {
        char low[32];
        snprintf(low, sizeof(low), "%s", key);
        for (char *c = low; *c; c++) *c = (char)tolower((unsigned char)*c);
        return upsert_toml_key("strength", low, vstr);
    }

    int idx = strength_key_from_name(key);
    if (idx < 0) {
        fprintf(stderr, "[dtheme] Unknown strength key: '%s'. Valid keys: global, surfaces, text, accents, semantic, ansi, background, foreground, surface, on_surface, surface_variant, on_surface_variant, outline, outline_variant, primary, secondary, tertiary, error, warning, success, color0..color15.\n", key);
        return false;
    }
    return upsert_toml_key("strength", strength_key_name((StrengthKey)idx), vstr);
}

bool config_reset_strengths(void) {
    char *orig = read_file_str(g_paths.config_file);
    if (!orig) return write_default_config(g_paths.config_file, "vercel-black", false);

    size_t cap = strlen(orig) + 512;
    char *out = malloc(cap);
    if (!out) { free(orig); return false; }
    out[0] = '\0';

    bool skipping_strength = false;
    bool wrote_strength = false;
    const char *default_sec =
        "[strength]\n"
        "surfaces = 1.00\n"
        "text = 1.00\n"
        "accents = 0.00\n"
        "semantic = 0.65\n"
        "ansi = 0.00\n\n";

    char *p = orig;
    while (*p) {
        char *nl = strchr(p, '\n');
        size_t llen = nl ? (size_t)(nl - p) : strlen(p);
        char line[1024];
        size_t copy_len = llen < sizeof(line) - 1 ? llen : sizeof(line) - 1;
        memcpy(line, p, copy_len);
        line[copy_len] = '\0';

        char check[1024];
        strcpy(check, line);
        char *t = trim_ws(check);

        if (t[0] == '[') {
            if (strcmp(t, "[strength]") == 0) {
                skipping_strength = true;
                if (!wrote_strength) {
                    strcat(out, default_sec);
                    wrote_strength = true;
                }
                p = nl ? (nl + 1) : (p + llen);
                continue;
            } else {
                skipping_strength = false;
            }
        }

        if (!skipping_strength) {
            strcat(out, line);
            strcat(out, "\n");
        }
        p = nl ? (nl + 1) : (p + llen);
    }

    if (!wrote_strength) {
        strcat(out, "\n");
        strcat(out, default_sec);
    }

    bool ok = atomic_write(g_paths.config_file, out);
    free(out);
    free(orig);
    return ok;
}

// ============================================================================
// 4. CUSTOM PRESET TOML LOADER & EXPORTER
// ============================================================================

static void set_palette_field(PresetPalette *pp, const char *key, uint32_t argb) {
    if (strcasecmp(key, "background") == 0) pp->background = argb;
    else if (strcasecmp(key, "foreground") == 0 || strcasecmp(key, "on_background") == 0) pp->foreground = argb;
    else if (strcasecmp(key, "surface") == 0) pp->surface = argb;
    else if (strcasecmp(key, "on_surface") == 0) pp->on_surface = argb;
    else if (strcasecmp(key, "surface_variant") == 0) pp->surface_variant = argb;
    else if (strcasecmp(key, "on_surface_variant") == 0) pp->on_surface_variant = argb;
    else if (strcasecmp(key, "outline") == 0) pp->outline = argb;
    else if (strcasecmp(key, "outline_variant") == 0) pp->outline_variant = argb;
    else if (strcasecmp(key, "inverse_surface") == 0) pp->inverse_surface = argb;
    else if (strcasecmp(key, "inverse_on_surface") == 0) pp->inverse_on_surface = argb;
    else if (strcasecmp(key, "primary") == 0) pp->primary = argb;
    else if (strcasecmp(key, "secondary") == 0) pp->secondary = argb;
    else if (strcasecmp(key, "tertiary") == 0) pp->tertiary = argb;
    else if (strcasecmp(key, "error") == 0) pp->error = argb;
    else if (strcasecmp(key, "warning") == 0) pp->warning = argb;
    else if (strcasecmp(key, "success") == 0) pp->success = argb;
    else if (strncasecmp(key, "color", 5) == 0 && isdigit((unsigned char)key[5])) {
        int idx = atoi(key + 5);
        if (idx >= 0 && idx < 16) pp->ansi[idx] = argb;
    }
}

bool load_custom_preset_file(const char *path, const char *name, InspirationPreset *out) {
    char *txt = read_file_str(path);
    if (!txt) return false;

    // Seed with vercel-black defaults so partial custom presets remain valid
    *out = *builtin_preset_at(0);
    out->is_builtin = false;
    snprintf(out->name, sizeof(out->name), "%s", name);
    snprintf(out->description, sizeof(out->description), "Custom inspiration preset (%s)", path);
    snprintf(out->source_path, sizeof(out->source_path), "%s", path);

    enum { P_META, P_DARK, P_LIGHT } sec = P_META;
    char *saveptr = NULL;
    for (char *line = strtok_r(txt, "\n", &saveptr); line; line = strtok_r(NULL, "\n", &saveptr)) {
        char *t = trim_ws(line);
        if (!t[0] || t[0] == '#') continue;
        if (t[0] == '[') {
            if (strcasecmp(t, "[dark]") == 0) sec = P_DARK;
            else if (strcasecmp(t, "[light]") == 0) sec = P_LIGHT;
            else sec = P_META;
            continue;
        }
        char *eq = strchr(t, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = trim_ws(t);
        char *v = trim_ws(eq + 1);

        char vstr[128] = {0};
        if (!parse_toml_value_str(v, vstr, sizeof(vstr))) continue;

        if (sec == P_META) {
            if (strcasecmp(k, "name") == 0) snprintf(out->name, sizeof(out->name), "%s", vstr);
            else if (strcasecmp(k, "description") == 0) snprintf(out->description, sizeof(out->description), "%s", vstr);
        } else {
            uint32_t argb = 0;
            if (parse_hex_argb(vstr, &argb)) {
                set_palette_field(sec == P_DARK ? &out->dark : &out->light, k, argb);
            }
        }
    }

    free(txt);
    return true;
}

static void append_palette_toml(char *buf, size_t cap, const char *sec, const PresetPalette *pp) {
    char c[32][8];
    hex6_str(pp->background, c[0]);
    hex6_str(pp->foreground, c[1]);
    hex6_str(pp->surface, c[2]);
    hex6_str(pp->on_surface, c[3]);
    hex6_str(pp->surface_variant, c[4]);
    hex6_str(pp->on_surface_variant, c[5]);
    hex6_str(pp->outline, c[6]);
    hex6_str(pp->outline_variant, c[7]);
    hex6_str(pp->inverse_surface, c[8]);
    hex6_str(pp->inverse_on_surface, c[9]);
    hex6_str(pp->primary, c[10]);
    hex6_str(pp->secondary, c[11]);
    hex6_str(pp->tertiary, c[12]);
    hex6_str(pp->error, c[13]);
    hex6_str(pp->warning, c[14]);
    hex6_str(pp->success, c[15]);
    for (int i = 0; i < 16; i++) hex6_str(pp->ansi[i], c[16 + i]);

    size_t len = strlen(buf);
    snprintf(buf + len, cap - len,
        "[%s]\n"
        "background = \"%s\"\n"
        "foreground = \"%s\"\n"
        "surface = \"%s\"\n"
        "on_surface = \"%s\"\n"
        "surface_variant = \"%s\"\n"
        "on_surface_variant = \"%s\"\n"
        "outline = \"%s\"\n"
        "outline_variant = \"%s\"\n"
        "inverse_surface = \"%s\"\n"
        "inverse_on_surface = \"%s\"\n"
        "primary = \"%s\"\n"
        "secondary = \"%s\"\n"
        "tertiary = \"%s\"\n"
        "error = \"%s\"\n"
        "warning = \"%s\"\n"
        "success = \"%s\"\n"
        "color0 = \"%s\"\ncolor1 = \"%s\"\ncolor2 = \"%s\"\ncolor3 = \"%s\"\n"
        "color4 = \"%s\"\ncolor5 = \"%s\"\ncolor6 = \"%s\"\ncolor7 = \"%s\"\n"
        "color8 = \"%s\"\ncolor9 = \"%s\"\ncolor10 = \"%s\"\ncolor11 = \"%s\"\n"
        "color12 = \"%s\"\ncolor13 = \"%s\"\ncolor14 = \"%s\"\ncolor15 = \"%s\"\n\n",
        sec,
        c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9],
        c[10], c[11], c[12], c[13], c[14], c[15],
        c[16], c[17], c[18], c[19], c[20], c[21], c[22], c[23],
        c[24], c[25], c[26], c[27], c[28], c[29], c[30], c[31]);
}

bool export_preset_toml(const InspirationPreset *preset, const char *out_path) {
    char buf[8192];
    snprintf(buf, sizeof(buf),
        "# dtheme custom inspiration preset\n"
        "[meta]\n"
        "name = \"%s\"\n"
        "description = \"%s\"\n\n",
        preset->name, preset->description);
    append_palette_toml(buf, sizeof(buf), "dark", &preset->dark);
    append_palette_toml(buf, sizeof(buf), "light", &preset->light);
    return atomic_write(out_path, buf);
}

// ============================================================================
// 5. MODE STATE & CLI DISPLAY HELPERS
// ============================================================================

void read_mode(char out[16]) {
    char *txt = read_file_str(g_paths.mode_file);
    if (!txt) txt = read_file_str(g_paths.legacy_mode_file);
    if (!txt) {
        strcpy(out, "dark");
        return;
    }
    for (char *p = txt; *p; p++) {
        if (*p == '\n' || *p == '\r' || *p == ' ') { *p = '\0'; break; }
    }
    if (strcmp(txt, "dark") == 0 || strcmp(txt, "light") == 0) {
        snprintf(out, 16, "%s", txt);
    } else {
        strcpy(out, "dark");
    }
    free(txt);
}

void save_mode(const char *mode) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%s\n", mode);
    atomic_write(g_paths.mode_file, buf);

    struct stat lst;
    if (lstat(g_paths.legacy_mode_file, &lst) != 0 || !S_ISLNK(lst.st_mode)) {
        atomic_write(g_paths.legacy_mode_file, buf);
    }
}

void print_config_summary(const DthemeConfig *cfg) {
    printf("Config file:  %s%s\n", g_paths.config_file,
           access(g_paths.config_file, R_OK) == 0 ? "" : " (not created yet; run `dtheme init`)");
    printf("Inspiration:  %s\n", cfg->inspiration);
    printf("\nGroup strengths (0.00 = wallpaper, 1.00 = inspiration preset):\n");
    printf("  global   = %.2f%s\n", cfg->global_strength, cfg->has_global ? "" : " (default)");
    printf("  surfaces = %.2f%s\n", cfg->surfaces, cfg->has_surfaces ? "" : " (default)");
    printf("  text     = %.2f%s\n", cfg->text, cfg->has_text ? "" : " (default)");
    printf("  accents  = %.2f%s\n", cfg->accents, cfg->has_accents ? "" : " (default)");
    printf("  semantic = %.2f%s\n", cfg->semantic, cfg->has_semantic ? "" : " (default)");
    printf("  ansi     = %.2f%s\n", cfg->ansi, cfg->has_ansi ? "" : " (default)");

    printf("\nEffective per-color strengths:\n");
    for (int i = 0; i < STRENGTH_KEY_COUNT; i++) {
        double v = effective_strength(cfg, (StrengthKey)i);
        const char *tag = (cfg->per_color[i] >= 0.0) ? " (override)" : "";
        printf("  %-20s = %.2f%s\n", strength_key_name((StrengthKey)i), v, tag);
    }
}

void list_all_presets(const char *active_name) {
    printf("Built-in inspiration presets:\n");
    int n = builtin_preset_count();
    for (int i = 0; i < n; i++) {
        const InspirationPreset *p = builtin_preset_at(i);
        bool active = (active_name && strcasecmp(p->name, active_name) == 0);
        printf("  %s %-14s  %s\n", active ? "*" : " ", p->name, p->description);
    }

    DIR *d = opendir(g_paths.presets_dir);
    if (d) {
        bool header = false;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            size_t len = strlen(ent->d_name);
            if (len <= 5 || strcmp(ent->d_name + len - 5, ".toml") != 0) continue;
            if (!header) {
                printf("\nCustom presets (%s):\n", g_paths.presets_dir);
                header = true;
            }
            char pname[DTHEME_MAX_PRESET_NAME] = {0};
            size_t nlen = len - 5;
            if (nlen >= sizeof(pname)) nlen = sizeof(pname) - 1;
            memcpy(pname, ent->d_name, nlen);
            bool active = (active_name && strcasecmp(pname, active_name) == 0);
            printf("  %s %-14s  (%s/%s)\n", active ? "*" : " ", pname, g_paths.presets_dir, ent->d_name);
        }
        closedir(d);
    }
}

static void print_palette_preview(const char *label, const PresetPalette *pp) {
    char bg[8], sf[8], sfv[8], fg[8], p[8], s[8], t[8], e[8], w[8], ok[8];
    hex6_str(pp->background, bg);
    hex6_str(pp->surface, sf);
    hex6_str(pp->surface_variant, sfv);
    hex6_str(pp->foreground, fg);
    hex6_str(pp->primary, p);
    hex6_str(pp->secondary, s);
    hex6_str(pp->tertiary, t);
    hex6_str(pp->error, e);
    hex6_str(pp->warning, w);
    hex6_str(pp->success, ok);
    printf("  [%s]\n", label);
    printf("    surfaces:  bg=%s  surface=%s  variant=%s  fg=%s\n", bg, sf, sfv, fg);
    printf("    accents:   primary=%s  secondary=%s  tertiary=%s\n", p, s, t);
    printf("    semantic:  error=%s  warning=%s  success=%s\n", e, w, ok);
}

void show_preset_details(const InspirationPreset *p) {
    printf("Preset:      %s (%s)\n", p->name, p->is_builtin ? "built-in" : p->source_path);
    printf("Description: %s\n", p->description);
    print_palette_preview("dark", &p->dark);
    print_palette_preview("light", &p->light);
}
