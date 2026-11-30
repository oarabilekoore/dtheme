#ifndef DTHEME_H
#define DTHEME_H

#define _GNU_SOURCE
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include <sys/types.h>

#define DTHEME_VERSION "1.0.0"
#define DTHEME_CACHE_VER "dtheme-v1"
#define DTHEME_BUF_PATH (PATH_MAX + 256)
#define DTHEME_SDDM_DIR "/var/lib/sddm-quickshell"

#define DTHEME_THUMB_SIZE 64
#define DTHEME_MAX_PRESET_NAME 64

// ============================================================================
// Color & Preset Data Structures
// ============================================================================

typedef struct {
    double hue;
    double chroma;
    double j;
} Cam16;

typedef struct {
    uint32_t source_argb;
    double h1, c1, l1;
    double h2, c2, l2;
    double h3, c3, l3;
    bool is_monochrome;
} WallpaperProfile;

typedef struct {
    char color[8];
    char on_color[8];
    char container[8];
    char on_container[8];
} SupportColor;

// A single mode (dark or light) palette of an inspiration theme preset.
typedef struct {
    uint32_t background;
    uint32_t foreground;
    uint32_t surface;
    uint32_t on_surface;
    uint32_t surface_variant;
    uint32_t on_surface_variant;
    uint32_t outline;
    uint32_t outline_variant;
    uint32_t inverse_surface;
    uint32_t inverse_on_surface;

    uint32_t primary;
    uint32_t secondary;
    uint32_t tertiary;

    uint32_t error;
    uint32_t warning;
    uint32_t success;

    uint32_t ansi[16];
} PresetPalette;

typedef struct {
    char name[DTHEME_MAX_PRESET_NAME];
    char description[128];
    bool is_builtin;
    char source_path[DTHEME_BUF_PATH];
    PresetPalette dark;
    PresetPalette light;
} InspirationPreset;

// Color keys that support individual inspiration strength overrides (0.0..1.0).
// 0.0 = 100% wallpaper-derived adaptive color
// 1.0 = 100% inspiration preset color
typedef enum {
    STRENGTH_BACKGROUND = 0,
    STRENGTH_FOREGROUND,
    STRENGTH_SURFACE,
    STRENGTH_ON_SURFACE,
    STRENGTH_SURFACE_VARIANT,
    STRENGTH_ON_SURFACE_VARIANT,
    STRENGTH_OUTLINE,
    STRENGTH_OUTLINE_VARIANT,
    STRENGTH_PRIMARY,
    STRENGTH_SECONDARY,
    STRENGTH_TERTIARY,
    STRENGTH_ERROR,
    STRENGTH_WARNING,
    STRENGTH_SUCCESS,
    STRENGTH_COLOR0,
    STRENGTH_COLOR1,
    STRENGTH_COLOR2,
    STRENGTH_COLOR3,
    STRENGTH_COLOR4,
    STRENGTH_COLOR5,
    STRENGTH_COLOR6,
    STRENGTH_COLOR7,
    STRENGTH_COLOR8,
    STRENGTH_COLOR9,
    STRENGTH_COLOR10,
    STRENGTH_COLOR11,
    STRENGTH_COLOR12,
    STRENGTH_COLOR13,
    STRENGTH_COLOR14,
    STRENGTH_COLOR15,
    STRENGTH_KEY_COUNT
} StrengthKey;

typedef struct {
    char inspiration[DTHEME_MAX_PRESET_NAME];

    // Global fallback and group strengths (0.0..1.0)
    double global_strength;
    bool has_global;

    double surfaces;
    bool has_surfaces;
    double text;
    bool has_text;
    double accents;
    bool has_accents;
    double semantic;
    bool has_semantic;
    double ansi;
    bool has_ansi;

    // Per-color overrides; negative (< 0.0) means inherit from group/global.
    double per_color[STRENGTH_KEY_COUNT];
} DthemeConfig;

typedef struct {
    char background[8], on_background[8];
    char surface[8], on_surface[8], surface_variant[8], on_surface_variant[8];
    char primary[8], on_primary[8], primary_container[8], on_primary_container[8];
    char secondary[8], on_secondary[8], secondary_container[8], on_secondary_container[8];
    char tertiary[8], on_tertiary[8], tertiary_container[8], on_tertiary_container[8];
    char error[8], on_error[8], error_container[8], on_error_container[8];
    char outline[8], outline_variant[8];
    char inverse_surface[8], inverse_on_surface[8], inverse_primary[8];
    char shadow[8], scrim[8];
    SupportColor success;
    SupportColor warning;
    char ansi[16][8];
    char _source[8];
    char _mode[16];
    char _inspiration[DTHEME_MAX_PRESET_NAME];
    char _cache_key[64];
} ThemeRoles;

// Global runtime paths initialized once at startup.
typedef struct {
    char home[PATH_MAX];
    char cache_dir[DTHEME_BUF_PATH];
    char cache_file[DTHEME_BUF_PATH + 64];
    char apply_lock[DTHEME_BUF_PATH + 64];
    char watch_lock[DTHEME_BUF_PATH + 64];
    char theme_dir[DTHEME_BUF_PATH];
    char mode_file[DTHEME_BUF_PATH + 64];
    char legacy_mode_file[DTHEME_BUF_PATH];
    char config_file[DTHEME_BUF_PATH + 64];
    char templates_dir[DTHEME_BUF_PATH + 64];
    char themes_dir[DTHEME_BUF_PATH + 64];
    char presets_dir[DTHEME_BUF_PATH + 64];
    char wallust_config[DTHEME_BUF_PATH];
    char wallust_templates_dir[DTHEME_BUF_PATH];
    char current_wallpaper[PATH_MAX];
    bool no_notify;
} DthemePaths;

extern DthemePaths g_paths;

// ============================================================================
// Module Prototypes
// ============================================================================

// color.c
int clamp_i(int v, int lo, int hi);
double clamp_d(double v, double lo, double hi);
bool parse_hex_argb(const char *s, uint32_t *out);
void hex6_str(uint32_t argb, char out[8]);
void hex_mix(const char *hex_a, const char *hex_b, double t, char out[8]);
void hex_darken(const char *hex_c, double t, char out[8]);
double lstar_from_argb(uint32_t argb);
Cam16 cam16_from_argb(uint32_t argb);
uint32_t hct_solve_to_argb(double hue, double chroma, double lstar);

int builtin_preset_count(void);
const InspirationPreset *builtin_preset_at(int idx);
bool resolve_preset(const char *name, InspirationPreset *out);
WallpaperProfile extract_wallpaper_profile(const char *image_path);
void build_roles(const char *wallpaper, const char *mode,
                 const DthemeConfig *cfg, const InspirationPreset *preset,
                 ThemeRoles *r);

// config.c
void init_paths(const char *config_override);
char *trim_ws(char *s);
const char *strength_key_name(StrengthKey k);
int strength_key_from_name(const char *name);
double effective_strength(const DthemeConfig *cfg, StrengthKey k);
void config_set_defaults(DthemeConfig *cfg);
bool load_config(DthemeConfig *cfg);
bool write_default_config(const char *path, const char *inspiration, bool force);
bool config_set_inspiration(const char *preset_name);
bool config_set_strength(const char *key, double val);
bool config_reset_strengths(void);
bool export_preset_toml(const InspirationPreset *preset, const char *out_path);
bool load_custom_preset_file(const char *path, const char *name, InspirationPreset *out);
void read_mode(char out[16]);
void save_mode(const char *mode);
void print_config_summary(const DthemeConfig *cfg);
void list_all_presets(const char *active_name);
void show_preset_details(const InspirationPreset *p);

// template.c
bool write_dtheme_scheme(const ThemeRoles *r, char scheme_out[DTHEME_BUF_PATH + 128]);
void port_wallust_templates(bool force_overwrite);
bool render_configured_templates(const ThemeRoles *r);
int cmd_list_templates(void);
bool extract_toml_quoted(const char *line, const char *field, char *out, size_t out_sz);

// system.c
void mkdir_p(const char *dir_path);
void mkdir_parent(const char *file_path);
char *read_file_str(const char *path);
bool atomic_write(const char *path, const char *content);
bool copy_file_atomic(const char *src, const char *dst, mode_t perms);
bool json_extract_str(const char *json, const char *key, char *out, size_t out_sz);
void compute_cache_key(const char *wallpaper, const char *mode,
                       const DthemeConfig *cfg, const InspirationPreset *preset,
                       char out[64]);
bool load_cached_roles(const char *key, ThemeRoles *r);
void save_cached_roles(const ThemeRoles *r);
bool query_wallpaper(char out[PATH_MAX]);
void sync_sddm_assets(const char *wallpaper, const ThemeRoles *r);
void notify_clients(void);
void set_desktop_preference(const char *mode);
bool apply_theme(const char *wallpaper, const char *mode,
                 const DthemeConfig *cfg, bool force);
bool apply_current(const char *explicit_wp, const char *preset_override, bool force);
int select_mode(const char *cmd, const char *preset_override);
int watch_loop(const char *preset_override);
int cmd_sync_sddm(const char *explicit_wp, const char *preset_override);

#endif // DTHEME_H
