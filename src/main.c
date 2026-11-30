#include "dtheme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static void print_usage(void) {
    printf(
        "dtheme %s — Inspiration-driven adaptive desktop theme engine\n"
        "\n"
        "Usage:\n"
        "  dtheme [options] <command> [args...]\n"
        "\n"
        "Options:\n"
        "  -c, --config <path>     Use a custom config file (default: ~/.config/theme/config.toml)\n"
        "  -p, --preset <name>     Temporarily override the inspiration preset for this run\n"
        "  --no-notify             Render files without sending client reload notifications\n"
        "  -v, --version           Print version information\n"
        "  -h, --help              Show this help message\n"
        "\n"
        "Commands:\n"
        "  info                    Show mode, inspiration preset, strengths, wallpaper & paths (default)\n"
        "  status                  Print persisted appearance mode (dark | light)\n"
        "  dark | light | toggle   Switch appearance mode and regenerate all templates\n"
        "  apply [IMAGE]           Force re-render all templates for active (or given) wallpaper\n"
        "  watch                   Daemon mode: watch wallpaper, mode, and config changes\n"
        "\n"
        "Configuration & Inspiration:\n"
        "  init [--force] [PATH]   Create a documented config.toml (use -p <name> to pick starter preset)\n"
        "  config [show|path]      Display effective configuration or config file path\n"
        "  preset list             List built-in and custom inspiration presets\n"
        "  preset show [NAME]      Show dark/light colors of a preset (defaults to active preset)\n"
        "  preset set <NAME>       Set inspiration preset in config.toml and apply immediately\n"
        "  preset export <N> [OUT] Export a preset to TOML (~/.config/theme/presets/<name>.toml)\n"
        "  strength [list]         Show group and per-color inspiration strengths (0.00..1.00)\n"
        "  strength get <KEY>      Print effective strength for a group or color key\n"
        "  strength set <K> <VAL>  Set strength (0.0=wallpaper, 1.0=preset) and apply immediately\n"
        "  strength reset          Reset [strength] section to defaults and apply\n"
        "\n"
        "Utilities:\n"
        "  palette | colors        Print active cached semantic palette JSON\n"
        "  templates | list        List registered templates from config.toml\n"
        "  sync-sddm [IMAGE]       Sync active wallpaper, palette, avatar, and font to SDDM\n"
        "  setup                   Initialize ~/.config/theme directories and config\n"
        "  import-wallust          Import legacy ~/.config/wallust templates and config\n"
        "\n"
        "Strength Keys:\n"
        "  Groups:  global, surfaces, text, accents, semantic, ansi\n"
        "  Colors:  background, foreground, surface, on_surface, surface_variant,\n"
        "           on_surface_variant, outline, outline_variant, primary, secondary,\n"
        "           tertiary, error, warning, success, color0..color15\n"
        "\n"
        "Examples:\n"
        "  dtheme init -p nord\n"
        "  dtheme preset set vercel-black\n"
        "  dtheme strength set primary 0.35\n"
        "  dtheme strength set background 0.85\n"
        "  dtheme apply ~/Pictures/Wallpapers/sample.jpg\n",
        DTHEME_VERSION);
}

static bool parse_double_strict(const char *s, double *out) {
    if (!s || !s[0]) return false;
    char *end = NULL;
    double v = strtod(s, &end);
    if (end == s || *end != '\0') return false;
    *out = v;
    return true;
}

static int cmd_info(const char *preset_override) {
    DthemeConfig cfg;
    load_config(&cfg);
    if (preset_override && preset_override[0]) {
        snprintf(cfg.inspiration, sizeof(cfg.inspiration), "%s", preset_override);
    }
    InspirationPreset p;
    bool valid_p = resolve_preset(cfg.inspiration, &p);

    char mode[16];
    read_mode(mode);
    char wp[PATH_MAX] = {0};
    query_wallpaper(wp);

    printf("dtheme %s\n", DTHEME_VERSION);
    printf("  mode:        %s\n", mode);
    printf("  inspiration: %s%s\n", valid_p ? p.name : cfg.inspiration,
           valid_p ? (p.is_builtin ? " (built-in)" : " (custom)") : " (unknown -> fallback vercel-black)");
    printf("  strengths:   surfaces=%.2f text=%.2f accents=%.2f semantic=%.2f ansi=%.2f\n",
           effective_strength(&cfg, STRENGTH_BACKGROUND),
           effective_strength(&cfg, STRENGTH_FOREGROUND),
           effective_strength(&cfg, STRENGTH_PRIMARY),
           effective_strength(&cfg, STRENGTH_ERROR),
           effective_strength(&cfg, STRENGTH_COLOR4));
    printf("  root:        %s\n", g_paths.theme_dir);
    printf("  config:      %s\n", g_paths.config_file);
    printf("  state:       %s\n", g_paths.mode_file);
    printf("  cache:       %s\n", g_paths.cache_file);
    printf("  wallpaper:   %s\n", wp[0] ? wp : "(none)");
    printf("  sddm sync:   %s (%s)\n", DTHEME_SDDM_DIR,
           access(DTHEME_SDDM_DIR, W_OK) == 0 ? "active" : "inactive");
    return 0;
}

static int cmd_init(int argc, char **argv, const char *preset_override) {
    bool force = false;
    const char *target = g_paths.config_file;
    const char *insp = (preset_override && preset_override[0]) ? preset_override : "vercel-black";

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--force") == 0 || strcmp(argv[i], "-f") == 0) {
            force = true;
        } else {
            target = argv[i];
        }
    }

    InspirationPreset check;
    if (!resolve_preset(insp, &check)) {
        fprintf(stderr, "[dtheme] Unknown inspiration preset '%s'. Run `dtheme preset list`.\n", insp);
        return 1;
    }

    char expanded[DTHEME_BUF_PATH + 256];
    if (target[0] == '~' && target[1] == '/') {
        snprintf(expanded, sizeof(expanded), "%s/%s", g_paths.home, target + 2);
    } else {
        snprintf(expanded, sizeof(expanded), "%s", target);
    }

    if (!force && access(expanded, F_OK) == 0) {
        fprintf(stderr, "[dtheme] Config already exists at %s (pass --force to overwrite).\n", expanded);
        return 1;
    }

    mkdir_p(g_paths.theme_dir);
    mkdir_p(g_paths.templates_dir);
    mkdir_p(g_paths.themes_dir);
    mkdir_p(g_paths.presets_dir);

    if (!write_default_config(expanded, check.name, force)) {
        fprintf(stderr, "[dtheme] Failed to write config file: %s\n", expanded);
        return 1;
    }
    printf("[dtheme] Created config at %s (inspiration: %s)\n", expanded, check.name);
    return 0;
}

static int cmd_preset(int argc, char **argv, const char *preset_override) {
    DthemeConfig cfg;
    load_config(&cfg);
    if (preset_override && preset_override[0]) {
        snprintf(cfg.inspiration, sizeof(cfg.inspiration), "%s", preset_override);
    }

    if (argc == 0 || strcmp(argv[0], "list") == 0) {
        list_all_presets(cfg.inspiration);
        return 0;
    }

    if (strcmp(argv[0], "show") == 0) {
        const char *name = (argc >= 2) ? argv[1] : cfg.inspiration;
        InspirationPreset p;
        if (!resolve_preset(name, &p)) {
            fprintf(stderr, "[dtheme] Unknown preset: %s\n", name);
            return 1;
        }
        show_preset_details(&p);
        return 0;
    }

    if (strcmp(argv[0], "export") == 0) {
        const char *name = (argc >= 2) ? argv[1] : cfg.inspiration;
        InspirationPreset p;
        if (!resolve_preset(name, &p)) {
            fprintf(stderr, "[dtheme] Unknown preset: %s\n", name);
            return 1;
        }
        char dst[DTHEME_BUF_PATH + 256];
        if (argc >= 3) {
            snprintf(dst, sizeof(dst), "%s", argv[2]);
        } else {
            mkdir_p(g_paths.presets_dir);
            snprintf(dst, sizeof(dst), "%s/%s.toml", g_paths.presets_dir, p.name);
        }
        if (!export_preset_toml(&p, dst)) {
            fprintf(stderr, "[dtheme] Failed to export preset to %s\n", dst);
            return 1;
        }
        printf("[dtheme] Exported preset '%s' -> %s\n", p.name, dst);
        return 0;
    }

    const char *new_preset = (strcmp(argv[0], "set") == 0) ? (argc >= 2 ? argv[1] : NULL) : argv[0];
    if (!new_preset || !new_preset[0]) {
        fprintf(stderr, "Usage: dtheme preset set <name>\n");
        return 2;
    }
    if (!config_set_inspiration(new_preset)) {
        return 1;
    }
    printf("[dtheme] Set inspiration preset to '%s' in %s\n", new_preset, g_paths.config_file);
    return apply_current(NULL, NULL, true) ? 0 : 1;
}

static int cmd_strength(int argc, char **argv) {
    DthemeConfig cfg;
    load_config(&cfg);

    if (argc == 0 || strcmp(argv[0], "list") == 0 || strcmp(argv[0], "show") == 0) {
        print_config_summary(&cfg);
        return 0;
    }

    if (strcmp(argv[0], "reset") == 0) {
        if (!config_reset_strengths()) {
            fprintf(stderr, "[dtheme] Failed to reset strengths in %s\n", g_paths.config_file);
            return 1;
        }
        printf("[dtheme] Reset inspiration strengths to defaults.\n");
        return apply_current(NULL, NULL, true) ? 0 : 1;
    }

    if (strcmp(argv[0], "get") == 0) {
        if (argc < 2) {
            fprintf(stderr, "Usage: dtheme strength get <key>\n");
            return 2;
        }
        const char *k = argv[1];
        if (strcasecmp(k, "global") == 0 || strcasecmp(k, "all") == 0) {
            printf("%.2f\n", cfg.global_strength);
            return 0;
        }
        if (strcasecmp(k, "surfaces") == 0) { printf("%.2f\n", cfg.surfaces); return 0; }
        if (strcasecmp(k, "text") == 0)     { printf("%.2f\n", cfg.text); return 0; }
        if (strcasecmp(k, "accents") == 0)  { printf("%.2f\n", cfg.accents); return 0; }
        if (strcasecmp(k, "semantic") == 0) { printf("%.2f\n", cfg.semantic); return 0; }
        if (strcasecmp(k, "ansi") == 0)     { printf("%.2f\n", cfg.ansi); return 0; }
        int idx = strength_key_from_name(k);
        if (idx < 0) {
            fprintf(stderr, "[dtheme] Unknown strength key: %s\n", k);
            return 1;
        }
        printf("%.2f\n", effective_strength(&cfg, (StrengthKey)idx));
        return 0;
    }

    const char *key = NULL;
    const char *val_s = NULL;
    if (strcmp(argv[0], "set") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Usage: dtheme strength set <key> <0.0..1.0>\n");
            return 2;
        }
        key = argv[1];
        val_s = argv[2];
    } else if (argc >= 2) {
        key = argv[0];
        val_s = argv[1];
    } else {
        fprintf(stderr, "Usage: dtheme strength set <key> <0.0..1.0>\n");
        return 2;
    }

    double val = 0.0;
    if (!parse_double_strict(val_s, &val) || val < 0.0 || val > 1.0) {
        fprintf(stderr, "[dtheme] Strength value must be a number between 0.0 and 1.0 (got '%s').\n", val_s);
        return 2;
    }

    if (!config_set_strength(key, val)) {
        return 1;
    }
    printf("[dtheme] Set strength %s = %.2f in %s\n", key, val, g_paths.config_file);
    return apply_current(NULL, NULL, true) ? 0 : 1;
}

int main(int argc, char **argv) {
    const char *config_override = NULL;
    const char *preset_override = NULL;
    bool no_notify = false;
    bool flag_toggle = false;
    const char *flag_set_mode = NULL;

    char *pos[64];
    int npos = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage();
            return 0;
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
            printf("dtheme %s\n", DTHEME_VERSION);
            return 0;
        } else if ((strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--config") == 0) && i + 1 < argc) {
            config_override = argv[++i];
        } else if ((strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--preset") == 0) && i + 1 < argc) {
            preset_override = argv[++i];
        } else if (strcmp(argv[i], "--no-notify") == 0) {
            no_notify = true;
        } else if (strcmp(argv[i], "--toggle") == 0) {
            flag_toggle = true;
        } else if (strcmp(argv[i], "--set-mode") == 0 && i + 1 < argc) {
            flag_set_mode = argv[++i];
        } else if (npos < 64) {
            pos[npos++] = argv[i];
        }
    }

    init_paths(config_override);
    g_paths.no_notify = no_notify;

    if (flag_toggle) {
        return select_mode("toggle", preset_override);
    }
    if (flag_set_mode) {
        return select_mode(flag_set_mode, preset_override);
    }

    if (npos == 0) {
        return cmd_info(preset_override);
    }

    const char *cmd = pos[0];
    int sub_argc = npos - 1;
    char **sub_argv = pos + 1;
    const char *extra = (sub_argc >= 1) ? sub_argv[0] : NULL;

    if (strcmp(cmd, "help") == 0) {
        print_usage();
        return 0;
    }
    if (strcmp(cmd, "version") == 0) {
        printf("dtheme %s\n", DTHEME_VERSION);
        return 0;
    }
    if (strcmp(cmd, "info") == 0) {
        return cmd_info(preset_override);
    }
    if (strcmp(cmd, "status") == 0) {
        char mode[16];
        read_mode(mode);
        printf("%s\n", mode);
        return 0;
    }
    if (strcmp(cmd, "toggle") == 0 || strcmp(cmd, "light") == 0 || strcmp(cmd, "dark") == 0) {
        return select_mode(cmd, preset_override);
    }
    if (strcmp(cmd, "apply") == 0) {
        return apply_current(extra, preset_override, true) ? 0 : 1;
    }
    if (strcmp(cmd, "watch") == 0) {
        return watch_loop(preset_override);
    }
    if (strcmp(cmd, "init") == 0) {
        return cmd_init(sub_argc, sub_argv, preset_override);
    }
    if (strcmp(cmd, "config") == 0) {
        if (extra && strcmp(extra, "path") == 0) {
            printf("%s\n", g_paths.config_file);
            return 0;
        }
        DthemeConfig cfg;
        load_config(&cfg);
        print_config_summary(&cfg);
        return 0;
    }
    if (strcmp(cmd, "preset") == 0 || strcmp(cmd, "presets") == 0 || strcmp(cmd, "inspiration") == 0) {
        return cmd_preset(sub_argc, sub_argv, preset_override);
    }
    if (strcmp(cmd, "strength") == 0 || strcmp(cmd, "strengths") == 0) {
        return cmd_strength(sub_argc, sub_argv);
    }
    if (strcmp(cmd, "palette") == 0 || strcmp(cmd, "colors") == 0) {
        char *txt = read_file_str(g_paths.cache_file);
        if (!txt) {
            fprintf(stderr, "[dtheme] No cached palette at %s; run `dtheme apply` first.\n", g_paths.cache_file);
            return 1;
        }
        printf("%s", txt);
        free(txt);
        return 0;
    }
    if (strcmp(cmd, "templates") == 0 || strcmp(cmd, "list") == 0) {
        return cmd_list_templates();
    }
    if (strcmp(cmd, "sync-sddm") == 0) {
        return cmd_sync_sddm(extra, preset_override);
    }
    if (strcmp(cmd, "setup") == 0) {
        port_wallust_templates(false);
        printf("[dtheme] Initialized %s\n", g_paths.theme_dir);
        return 0;
    }
    if (strcmp(cmd, "import-wallust") == 0) {
        port_wallust_templates(true);
        printf("[dtheme] Ported wallust templates and config into %s\n", g_paths.theme_dir);
        return apply_current(extra, preset_override, true) ? 0 : 1;
    }

    // Convenience: passing an image path directly applies it
    if (access(cmd, R_OK) == 0) {
        return apply_current(cmd, preset_override, true) ? 0 : 1;
    }

    fprintf(stderr, "[dtheme] Unknown command or image file: %s (run `dtheme --help`)\n", cmd);
    return 2;
}
