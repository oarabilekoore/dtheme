#include "dtheme.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

bool write_dtheme_scheme(const ThemeRoles *r, char scheme_out[DTHEME_BUF_PATH + 128]) {
    snprintf(scheme_out, DTHEME_BUF_PATH + 128, "%s/dtheme.json", g_paths.themes_dir);
    char buf[2048];
    snprintf(buf, sizeof(buf),
        "{\n"
        "  \"meta\": {\n"
        "    \"generator\": \"dtheme\",\n"
        "    \"inspiration\": \"%s\",\n"
        "    \"mode\": \"%s\"\n"
        "  },\n"
        "  \"special\": {\n"
        "    \"background\": \"%s\",\n"
        "    \"foreground\": \"%s\",\n"
        "    \"cursor\": \"%s\"\n"
        "  },\n"
        "  \"colors\": {\n"
        "    \"color0\": \"%s\",\n"
        "    \"color1\": \"%s\",\n"
        "    \"color2\": \"%s\",\n"
        "    \"color3\": \"%s\",\n"
        "    \"color4\": \"%s\",\n"
        "    \"color5\": \"%s\",\n"
        "    \"color6\": \"%s\",\n"
        "    \"color7\": \"%s\",\n"
        "    \"color8\": \"%s\",\n"
        "    \"color9\": \"%s\",\n"
        "    \"color10\": \"%s\",\n"
        "    \"color11\": \"%s\",\n"
        "    \"color12\": \"%s\",\n"
        "    \"color13\": \"%s\",\n"
        "    \"color14\": \"%s\",\n"
        "    \"color15\": \"%s\"\n"
        "  }\n"
        "}\n",
        r->_inspiration, r->_mode,
        r->background, r->on_background, r->primary,
        r->ansi[0],  r->ansi[1],  r->ansi[2],  r->ansi[3],
        r->ansi[4],  r->ansi[5],  r->ansi[6],  r->ansi[7],
        r->ansi[8],  r->ansi[9],  r->ansi[10], r->ansi[11],
        r->ansi[12], r->ansi[13], r->ansi[14], r->ansi[15]);
    return atomic_write(scheme_out, buf);
}

void port_wallust_templates(bool force_overwrite) {
    mkdir_p(g_paths.theme_dir);
    mkdir_p(g_paths.templates_dir);
    mkdir_p(g_paths.themes_dir);
    mkdir_p(g_paths.presets_dir);

    DIR *d = opendir(g_paths.wallust_templates_dir);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (ent->d_name[0] == '.') continue;
            char src[DTHEME_BUF_PATH + 512], dst[DTHEME_BUF_PATH + 512];
            snprintf(src, sizeof(src), "%s/%s", g_paths.wallust_templates_dir, ent->d_name);
            snprintf(dst, sizeof(dst), "%s/%s", g_paths.templates_dir, ent->d_name);
            struct stat st;
            if (stat(src, &st) != 0 || !S_ISREG(st.st_mode)) continue;
            if (!force_overwrite && access(dst, R_OK) == 0) continue;
            char *content = read_file_str(src);
            if (content) {
                atomic_write(dst, content);
                free(content);
            }
        }
        closedir(d);
    }

    char *w_conf = read_file_str(g_paths.wallust_config);
    char *t_conf = read_file_str(g_paths.config_file);

    if (!t_conf || force_overwrite) {
        if (w_conf && force_overwrite) {
            // Preserve dtheme [theme] + [strength] header and append wallust templates
            write_default_config(g_paths.config_file, "vercel-black", true);
            free(t_conf);
            t_conf = read_file_str(g_paths.config_file);
        } else if (!t_conf) {
            write_default_config(g_paths.config_file, "vercel-black", false);
            t_conf = read_file_str(g_paths.config_file);
        }
    }

    if (w_conf && t_conf) {
        char *w_copy = strdup(w_conf);
        size_t cap = strlen(t_conf) + strlen(w_conf) + 512;
        char *merged = malloc(cap);
        if (w_copy && merged) {
            strcpy(merged, t_conf);
            bool modified = false;
            bool in_templates = false;
            char *saveptr = NULL;
            for (char *line = strtok_r(w_copy, "\n", &saveptr); line; line = strtok_r(NULL, "\n", &saveptr)) {
                char *trimmed = trim_ws(line);
                if (trimmed[0] == '[') {
                    in_templates = (strncmp(trimmed, "[templates]", 11) == 0);
                    continue;
                }
                if (!in_templates || trimmed[0] == '#' || trimmed[0] == '\0') continue;

                char *eq = strchr(trimmed, '=');
                if (!eq || !strstr(trimmed, "template") || !strstr(trimmed, "target")) continue;

                char key[128] = {0};
                size_t klen = (size_t)(eq - trimmed);
                if (klen >= sizeof(key)) klen = sizeof(key) - 1;
                memcpy(key, trimmed, klen);
                key[klen] = '\0';
                char *ktrim = trim_ws(key);

                char needle1[160], needle2[160];
                snprintf(needle1, sizeof(needle1), "\n%s =", ktrim);
                snprintf(needle2, sizeof(needle2), "\n%s=", ktrim);

                if (!strstr(merged, needle1) && !strstr(merged, needle2)) {
                    size_t mlen = strlen(merged);
                    if (mlen > 0 && merged[mlen - 1] != '\n') strcat(merged, "\n");
                    strcat(merged, trimmed);
                    strcat(merged, "\n");
                    modified = true;
                }
            }
            if (modified) {
                atomic_write(g_paths.config_file, merged);
            }
            free(merged);
        } else {
            free(merged);
        }
        free(w_copy);
    }

    free(w_conf);
    free(t_conf);
}

static const char *resolve_template_var(const ThemeRoles *r, const char *name) {
    if (strcmp(name, "mode") == 0 || strcmp(name, "base") == 0) return r->_mode;
    if (strcmp(name, "inspiration") == 0 || strcmp(name, "preset") == 0) return r->_inspiration;
    if (strcmp(name, "wallpaper") == 0) return g_paths.current_wallpaper;

    if (strcmp(name, "background") == 0) return r->background;
    if (strcmp(name, "foreground") == 0 || strcmp(name, "on_background") == 0) return r->on_background;
    if (strcmp(name, "cursor") == 0 || strcmp(name, "primary") == 0) return r->primary;
    if (strcmp(name, "secondary") == 0) return r->secondary;
    if (strcmp(name, "tertiary") == 0) return r->tertiary;
    if (strcmp(name, "error") == 0) return r->error;
    if (strcmp(name, "success") == 0) return r->success.color;
    if (strcmp(name, "warning") == 0) return r->warning.color;

    if (strcmp(name, "surface") == 0) return r->surface;
    if (strcmp(name, "on_surface") == 0) return r->on_surface;
    if (strcmp(name, "surface_variant") == 0) return r->surface_variant;
    if (strcmp(name, "on_surface_variant") == 0) return r->on_surface_variant;
    if (strcmp(name, "outline") == 0) return r->outline;
    if (strcmp(name, "outline_variant") == 0) return r->outline_variant;

    if (strcmp(name, "on_primary") == 0) return r->on_primary;
    if (strcmp(name, "primary_container") == 0) return r->primary_container;
    if (strcmp(name, "on_primary_container") == 0) return r->on_primary_container;
    if (strcmp(name, "on_secondary") == 0) return r->on_secondary;
    if (strcmp(name, "secondary_container") == 0) return r->secondary_container;
    if (strcmp(name, "on_secondary_container") == 0) return r->on_secondary_container;
    if (strcmp(name, "on_tertiary") == 0) return r->on_tertiary;
    if (strcmp(name, "tertiary_container") == 0) return r->tertiary_container;
    if (strcmp(name, "on_tertiary_container") == 0) return r->on_tertiary_container;
    if (strcmp(name, "on_error") == 0) return r->on_error;
    if (strcmp(name, "error_container") == 0) return r->error_container;
    if (strcmp(name, "on_error_container") == 0) return r->on_error_container;
    if (strcmp(name, "warning_container") == 0) return r->warning.container;
    if (strcmp(name, "on_warning") == 0) return r->warning.on_color;
    if (strcmp(name, "on_warning_container") == 0) return r->warning.on_container;
    if (strcmp(name, "success_container") == 0) return r->success.container;
    if (strcmp(name, "on_success") == 0) return r->success.on_color;
    if (strcmp(name, "on_success_container") == 0) return r->success.on_container;
    if (strcmp(name, "inverse_surface") == 0) return r->inverse_surface;
    if (strcmp(name, "inverse_on_surface") == 0) return r->inverse_on_surface;
    if (strcmp(name, "inverse_primary") == 0) return r->inverse_primary;
    if (strcmp(name, "shadow") == 0) return r->shadow;
    if (strcmp(name, "scrim") == 0) return r->scrim;

    if (strncmp(name, "color", 5) == 0 && name[5] >= '0' && name[5] <= '9') {
        char *end = NULL;
        long idx = strtol(name + 5, &end, 10);
        if (end && *end == '\0' && idx >= 0 && idx < 16) {
            return r->ansi[idx];
        }
    }

    if (name[0] == '#' && strlen(name) == 7) return name;
    return NULL;
}

static bool eval_template_expr(const ThemeRoles *r, const char *raw_expr, char out[64]) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", raw_expr);

    char *saveptr = NULL;
    char *tok = strtok_r(buf, "|", &saveptr);
    if (!tok) return false;

    char *var_name = trim_ws(tok);
    const char *init_val = resolve_template_var(r, var_name);
    if (!init_val) return false;

    snprintf(out, 64, "%s", init_val);
    bool stripped = false;

    while ((tok = strtok_r(NULL, "|", &saveptr)) != NULL) {
        char *f = trim_ws(tok);
        if (strcmp(f, "strip") == 0) {
            if (out[0] == '#') {
                memmove(out, out + 1, strlen(out));
            }
            stripped = true;
        } else if (strncmp(f, "lighten(", 8) == 0) {
            double amt = atof(f + 8);
            char hex_in[16], hex_out[8];
            snprintf(hex_in, sizeof(hex_in), "%s%.7s", out[0] == '#' ? "" : "#", out);
            hex_mix(hex_in, "#ffffff", clamp_d(amt, 0.0, 1.0), hex_out);
            snprintf(out, 64, "%s", stripped ? hex_out + 1 : hex_out);
        } else if (strncmp(f, "darken(", 7) == 0) {
            double amt = atof(f + 7);
            char hex_in[16], hex_out[8];
            snprintf(hex_in, sizeof(hex_in), "%s%.7s", out[0] == '#' ? "" : "#", out);
            hex_mix(hex_in, "#000000", clamp_d(amt, 0.0, 1.0), hex_out);
            snprintf(out, 64, "%s", stripped ? hex_out + 1 : hex_out);
        } else if (strncmp(f, "blend(", 6) == 0) {
            char args[128];
            snprintf(args, sizeof(args), "%s", f + 6);
            char *rparen = strchr(args, ')');
            if (rparen) *rparen = '\0';
            char *comma = strchr(args, ',');
            double weight = 0.5;
            if (comma) {
                *comma = '\0';
                weight = atof(comma + 1);
            }
            char *other_name = trim_ws(args);
            const char *other_val = resolve_template_var(r, other_name);
            if (other_val && other_val[0] == '#') {
                char hex_in[16], hex_out[8];
                snprintf(hex_in, sizeof(hex_in), "%s%.7s", out[0] == '#' ? "" : "#", out);
                hex_mix(hex_in, other_val, clamp_d(weight, 0.0, 1.0), hex_out);
                snprintf(out, 64, "%s", stripped ? hex_out + 1 : hex_out);
            }
        }
    }
    return true;
}

static char *render_template_content(const ThemeRoles *r, const char *tpl) {
    size_t tpl_len = strlen(tpl);
    size_t cap = tpl_len * 2 + 256;
    char *out = malloc(cap);
    if (!out) return NULL;
    size_t len = 0;

    const char *p = tpl;
    while (*p) {
        if (p[0] == '{' && p[1] == '{') {
            const char *end = strstr(p + 2, "}}");
            if (end && (end - (p + 2)) < 200) {
                char expr[256];
                size_t elen = (size_t)(end - (p + 2));
                memcpy(expr, p + 2, elen);
                expr[elen] = '\0';

                char val[64];
                if (eval_template_expr(r, expr, val)) {
                    size_t vlen = strlen(val);
                    if (len + vlen + 1 >= cap) {
                        cap = (cap + vlen) * 2;
                        char *nb = realloc(out, cap);
                        if (!nb) { free(out); return NULL; }
                        out = nb;
                    }
                    memcpy(out + len, val, vlen);
                    len += vlen;
                    p = end + 2;
                    continue;
                }
            }
        }
        if (len + 2 >= cap) {
            cap *= 2;
            char *nb = realloc(out, cap);
            if (!nb) { free(out); return NULL; }
            out = nb;
        }
        out[len++] = *p++;
    }
    out[len] = '\0';
    return out;
}

bool extract_toml_quoted(const char *line, const char *field, char *out, size_t out_sz) {
    const char *p = strstr(line, field);
    while (p) {
        const char *after = p + strlen(field);
        while (*after == ' ' || *after == '\t') after++;
        if (*after == '=') {
            after++;
            while (*after == ' ' || *after == '\t') after++;
            char quote = (*after == '"' || *after == '\'') ? *after : '\0';
            if (quote) {
                after++;
                const char *end = strchr(after, quote);
                if (end) {
                    size_t len = (size_t)(end - after);
                    if (len >= out_sz) len = out_sz - 1;
                    memcpy(out, after, len);
                    out[len] = '\0';
                    return true;
                }
            }
        }
        p = strstr(p + 1, field);
    }
    return false;
}

static void expand_home_path(const char *raw, char out[DTHEME_BUF_PATH]) {
    if (raw[0] == '~' && raw[1] == '/') {
        snprintf(out, DTHEME_BUF_PATH, "%.*s/%.*s", 2048, g_paths.home, 2048, raw + 2);
    } else {
        snprintf(out, DTHEME_BUF_PATH, "%.*s", DTHEME_BUF_PATH - 1, raw);
    }
}

bool render_configured_templates(const ThemeRoles *r) {
    mkdir_p(g_paths.theme_dir);
    mkdir_p(g_paths.templates_dir);
    mkdir_p(g_paths.themes_dir);
    mkdir_p(g_paths.presets_dir);

    if (access(g_paths.config_file, R_OK) != 0) {
        port_wallust_templates(false);
    }

    char *conf = read_file_str(g_paths.config_file);
    if (!conf) return false;

    int rendered_count = 0;
    bool in_templates = false;
    char *saveptr = NULL;

    for (char *line = strtok_r(conf, "\n", &saveptr); line; line = strtok_r(NULL, "\n", &saveptr)) {
        char *trimmed = trim_ws(line);
        if (trimmed[0] == '#' || trimmed[0] == '\0') continue;
        if (trimmed[0] == '[') {
            in_templates = (strncmp(trimmed, "[templates]", 11) == 0);
            continue;
        }
        if (!in_templates) continue;

        char tpl_name[256] = {0}, raw_target[DTHEME_BUF_PATH] = {0};
        if (extract_toml_quoted(trimmed, "template", tpl_name, sizeof(tpl_name)) &&
            extract_toml_quoted(trimmed, "target", raw_target, sizeof(raw_target))) {
            char tpl_path[DTHEME_BUF_PATH + 256], target_path[DTHEME_BUF_PATH];
            if (tpl_name[0] == '/' || (tpl_name[0] == '~' && tpl_name[1] == '/')) {
                expand_home_path(tpl_name, tpl_path);
            } else {
                snprintf(tpl_path, sizeof(tpl_path), "%s/%s", g_paths.templates_dir, tpl_name);
            }
            expand_home_path(raw_target, target_path);

            char *tpl_str = read_file_str(tpl_path);
            if (!tpl_str) continue;
            char *rendered = render_template_content(r, tpl_str);
            if (rendered) {
                if (atomic_write(target_path, rendered)) {
                    rendered_count++;
                }
                free(rendered);
            }
            free(tpl_str);
        }
    }
    free(conf);
    return rendered_count > 0;
}

int cmd_list_templates(void) {
    char *conf = read_file_str(g_paths.config_file);
    if (!conf) {
        fprintf(stderr, "[dtheme] Cannot read %s (run `dtheme init` to create one)\n", g_paths.config_file);
        return 1;
    }
    bool in_templates = false;
    char *saveptr = NULL;
    printf("Configured templates (%s):\n", g_paths.config_file);
    for (char *line = strtok_r(conf, "\n", &saveptr); line; line = strtok_r(NULL, "\n", &saveptr)) {
        char *trimmed = trim_ws(line);
        if (trimmed[0] == '#' || trimmed[0] == '\0') continue;
        if (trimmed[0] == '[') {
            in_templates = (strncmp(trimmed, "[templates]", 11) == 0);
            continue;
        }
        if (!in_templates) continue;
        char *eq = strchr(trimmed, '=');
        if (!eq) continue;
        char name[64] = {0};
        size_t nlen = (size_t)(eq - trimmed);
        if (nlen >= sizeof(name)) nlen = sizeof(name) - 1;
        memcpy(name, trimmed, nlen);
        char *nt = trim_ws(name);
        char tpl[128] = {0}, dst[DTHEME_BUF_PATH] = {0};
        if (extract_toml_quoted(trimmed, "template", tpl, sizeof(tpl)) &&
            extract_toml_quoted(trimmed, "target", dst, sizeof(dst))) {
            printf("  %-14s %-24s -> %s\n", nt, tpl, dst);
        }
    }
    free(conf);
    return 0;
}
