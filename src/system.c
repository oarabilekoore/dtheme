#include "dtheme.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

// ============================================================================
// 1. ATOMIC FILE I/O & JSON EXTRACTION
// ============================================================================

void mkdir_p(const char *dir_path) {
    char tmp[DTHEME_BUF_PATH + 128];
    snprintf(tmp, sizeof(tmp), "%s", dir_path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

void mkdir_parent(const char *file_path) {
    char tmp[DTHEME_BUF_PATH + 128];
    snprintf(tmp, sizeof(tmp), "%s", file_path);
    char *slash = strrchr(tmp, '/');
    if (slash) {
        *slash = '\0';
        mkdir_p(tmp);
    }
}

char *read_file_str(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    rewind(f);
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    buf[rd] = '\0';
    fclose(f);
    return buf;
}

bool atomic_write(const char *path, const char *content) {
    mkdir_parent(path);
    char tmp[DTHEME_BUF_PATH + 64];
    const char *slash = strrchr(path, '/');
    if (slash) {
        size_t dir_len = (size_t)(slash - path);
        snprintf(tmp, sizeof(tmp), "%.*s/.%s.tmp.%d", (int)dir_len, path, slash + 1, getpid());
    } else {
        snprintf(tmp, sizeof(tmp), ".%s.tmp.%d", path, getpid());
    }
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;
    size_t len = strlen(content);
    ssize_t wr = write(fd, content, len);
    close(fd);
    if (wr < 0 || (size_t)wr != len) {
        unlink(tmp);
        return false;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

bool copy_file_atomic(const char *src, const char *dst, mode_t perms) {
    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) return false;

    char tmp[DTHEME_BUF_PATH + 64];
    const char *slash = strrchr(dst, '/');
    if (slash) {
        size_t dlen = (size_t)(slash - dst);
        snprintf(tmp, sizeof(tmp), "%.*s/.%s.tmp.%d", (int)dlen, dst, slash + 1, getpid());
    } else {
        snprintf(tmp, sizeof(tmp), ".%s.tmp.%d", dst, getpid());
    }

    int out_fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, perms);
    if (out_fd < 0) {
        close(in_fd);
        return false;
    }

    char buf[65536];
    ssize_t rd;
    bool ok = true;
    while ((rd = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;
        while (off < rd) {
            ssize_t wr = write(out_fd, buf + off, (size_t)(rd - off));
            if (wr <= 0) { ok = false; break; }
            off += wr;
        }
        if (!ok) break;
    }
    if (rd < 0) ok = false;
    fchmod(out_fd, perms);
    close(in_fd);
    close(out_fd);

    if (!ok || rename(tmp, dst) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

bool json_extract_str(const char *json, const char *key, char *out, size_t out_sz) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p && (*p == ' ' || *p == ':' || *p == '\t' || *p == '\n')) p++;
    if (*p != '"') return false;
    p++;
    const char *end = strchr(p, '"');
    if (!end) return false;
    size_t len = (size_t)(end - p);
    if (len >= out_sz) len = out_sz - 1;
    memcpy(out, p, len);
    out[len] = '\0';
    return true;
}

static bool json_extract_nested(const char *json, const char *parent, const char *key, char *out, size_t out_sz) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", parent);
    const char *p = strstr(json, pat);
    if (!p) return false;
    const char *brace = strchr(p, '{');
    if (!brace) return false;
    return json_extract_str(brace, key, out, out_sz);
}

// ============================================================================
// 2. CACHE MANAGEMENT
// ============================================================================

static void fnv_feed(uint64_t *h1, uint64_t *h2, const char *s) {
    for (const char *p = s; *p; p++) {
        *h1 ^= (uint8_t)(*p);
        *h1 *= 1099511628211ULL;
        *h2 ^= (uint8_t)(*p);
        *h2 = (*h2 << 13) | (*h2 >> 51);
        *h2 *= 14695981039346656037ULL;
    }
}

void compute_cache_key(const char *wallpaper, const char *mode,
                       const DthemeConfig *cfg, const InspirationPreset *preset,
                       char out[64]) {
    struct stat st;
    if (!wallpaper || !wallpaper[0] || stat(wallpaper, &st) != 0) {
        out[0] = '\0';
        return;
    }

    uint64_t h1 = 14695981039346656037ULL;
    uint64_t h2 = 1099511628211ULL;

    char raw[DTHEME_BUF_PATH + 256];
    snprintf(raw, sizeof(raw), "%s|%s|%ld|%ld|%ld|%s|%s",
             DTHEME_CACHE_VER, wallpaper,
             (long)st.st_mtim.tv_sec, (long)st.st_mtim.tv_nsec, (long)st.st_size,
             mode, preset->name);
    fnv_feed(&h1, &h2, raw);

    // Include custom preset mtime if loaded from disk
    if (!preset->is_builtin && preset->source_path[0]) {
        struct stat pst;
        if (stat(preset->source_path, &pst) == 0) {
            char pbuf[128];
            snprintf(pbuf, sizeof(pbuf), "|preset:%ld.%ld:%ld",
                     (long)pst.st_mtim.tv_sec, (long)pst.st_mtim.tv_nsec, (long)pst.st_size);
            fnv_feed(&h1, &h2, pbuf);
        }
    }

    // Include all effective per-color strengths so any strength change invalidates cache
    for (int i = 0; i < STRENGTH_KEY_COUNT; i++) {
        char sbuf[32];
        snprintf(sbuf, sizeof(sbuf), "|%.3f", effective_strength(cfg, (StrengthKey)i));
        fnv_feed(&h1, &h2, sbuf);
    }

    snprintf(out, 64, "%016llx%016llx", (unsigned long long)h1, (unsigned long long)h2);
}

bool load_cached_roles(const char *key, ThemeRoles *r) {
    char *txt = read_file_str(g_paths.cache_file);
    if (!txt) return false;

    char ck[64] = {0};
    if (!json_extract_str(txt, "_cache_key", ck, sizeof(ck)) || strcmp(ck, key) != 0) {
        free(txt);
        return false;
    }

    memset(r, 0, sizeof(*r));
#define LOAD_F(f) json_extract_str(txt, #f, r->f, sizeof(r->f))
    LOAD_F(background); LOAD_F(on_background);
    LOAD_F(surface); LOAD_F(on_surface); LOAD_F(surface_variant); LOAD_F(on_surface_variant);
    LOAD_F(primary); LOAD_F(on_primary); LOAD_F(primary_container); LOAD_F(on_primary_container);
    LOAD_F(secondary); LOAD_F(on_secondary); LOAD_F(secondary_container); LOAD_F(on_secondary_container);
    LOAD_F(tertiary); LOAD_F(on_tertiary); LOAD_F(tertiary_container); LOAD_F(on_tertiary_container);
    LOAD_F(error); LOAD_F(on_error); LOAD_F(error_container); LOAD_F(on_error_container);
    LOAD_F(outline); LOAD_F(outline_variant);
    LOAD_F(inverse_surface); LOAD_F(inverse_on_surface); LOAD_F(inverse_primary);
    LOAD_F(shadow); LOAD_F(scrim);
    LOAD_F(_source); LOAD_F(_mode); LOAD_F(_inspiration); LOAD_F(_cache_key);
#undef LOAD_F

    for (int i = 0; i < 16; i++) {
        char k[16];
        snprintf(k, sizeof(k), "ansi%d", i);
        json_extract_str(txt, k, r->ansi[i], 8);
    }

    json_extract_nested(txt, "success", "color", r->success.color, 8);
    json_extract_nested(txt, "success", "on_color", r->success.on_color, 8);
    json_extract_nested(txt, "success", "container", r->success.container, 8);
    json_extract_nested(txt, "success", "on_container", r->success.on_container, 8);
    json_extract_nested(txt, "warning", "color", r->warning.color, 8);
    json_extract_nested(txt, "warning", "on_color", r->warning.on_color, 8);
    json_extract_nested(txt, "warning", "container", r->warning.container, 8);
    json_extract_nested(txt, "warning", "on_container", r->warning.on_container, 8);

    free(txt);
    return r->primary[0] == '#' && r->background[0] == '#' && r->ansi[0][0] == '#';
}

void save_cached_roles(const ThemeRoles *r) {
    char buf[8192];
    snprintf(buf, sizeof(buf),
        "{\n"
        "  \"background\": \"%s\",\n"
        "  \"on_background\": \"%s\",\n"
        "  \"surface\": \"%s\",\n"
        "  \"on_surface\": \"%s\",\n"
        "  \"surface_variant\": \"%s\",\n"
        "  \"on_surface_variant\": \"%s\",\n"
        "  \"primary\": \"%s\",\n"
        "  \"on_primary\": \"%s\",\n"
        "  \"primary_container\": \"%s\",\n"
        "  \"on_primary_container\": \"%s\",\n"
        "  \"secondary\": \"%s\",\n"
        "  \"on_secondary\": \"%s\",\n"
        "  \"secondary_container\": \"%s\",\n"
        "  \"on_secondary_container\": \"%s\",\n"
        "  \"tertiary\": \"%s\",\n"
        "  \"on_tertiary\": \"%s\",\n"
        "  \"tertiary_container\": \"%s\",\n"
        "  \"on_tertiary_container\": \"%s\",\n"
        "  \"error\": \"%s\",\n"
        "  \"on_error\": \"%s\",\n"
        "  \"error_container\": \"%s\",\n"
        "  \"on_error_container\": \"%s\",\n"
        "  \"outline\": \"%s\",\n"
        "  \"outline_variant\": \"%s\",\n"
        "  \"inverse_surface\": \"%s\",\n"
        "  \"inverse_on_surface\": \"%s\",\n"
        "  \"inverse_primary\": \"%s\",\n"
        "  \"shadow\": \"%s\",\n"
        "  \"scrim\": \"%s\",\n"
        "  \"ansi0\": \"%s\", \"ansi1\": \"%s\", \"ansi2\": \"%s\", \"ansi3\": \"%s\",\n"
        "  \"ansi4\": \"%s\", \"ansi5\": \"%s\", \"ansi6\": \"%s\", \"ansi7\": \"%s\",\n"
        "  \"ansi8\": \"%s\", \"ansi9\": \"%s\", \"ansi10\": \"%s\", \"ansi11\": \"%s\",\n"
        "  \"ansi12\": \"%s\", \"ansi13\": \"%s\", \"ansi14\": \"%s\", \"ansi15\": \"%s\",\n"
        "  \"success\": {\n"
        "    \"color\": \"%s\",\n"
        "    \"on_color\": \"%s\",\n"
        "    \"container\": \"%s\",\n"
        "    \"on_container\": \"%s\"\n"
        "  },\n"
        "  \"warning\": {\n"
        "    \"color\": \"%s\",\n"
        "    \"on_color\": \"%s\",\n"
        "    \"container\": \"%s\",\n"
        "    \"on_container\": \"%s\"\n"
        "  },\n"
        "  \"_source\": \"%s\",\n"
        "  \"_mode\": \"%s\",\n"
        "  \"_inspiration\": \"%s\",\n"
        "  \"_cache_key\": \"%s\"\n"
        "}\n",
        r->background, r->on_background,
        r->surface, r->on_surface, r->surface_variant, r->on_surface_variant,
        r->primary, r->on_primary, r->primary_container, r->on_primary_container,
        r->secondary, r->on_secondary, r->secondary_container, r->on_secondary_container,
        r->tertiary, r->on_tertiary, r->tertiary_container, r->on_tertiary_container,
        r->error, r->on_error, r->error_container, r->on_error_container,
        r->outline, r->outline_variant,
        r->inverse_surface, r->inverse_on_surface, r->inverse_primary,
        r->shadow, r->scrim,
        r->ansi[0], r->ansi[1], r->ansi[2], r->ansi[3],
        r->ansi[4], r->ansi[5], r->ansi[6], r->ansi[7],
        r->ansi[8], r->ansi[9], r->ansi[10], r->ansi[11],
        r->ansi[12], r->ansi[13], r->ansi[14], r->ansi[15],
        r->success.color, r->success.on_color, r->success.container, r->success.on_container,
        r->warning.color, r->warning.on_color, r->warning.container, r->warning.on_container,
        r->_source, r->_mode, r->_inspiration, r->_cache_key);
    atomic_write(g_paths.cache_file, buf);
}

// ============================================================================
// 3. SUBPROCESSES, WALLPAPER QUERY, SDDM, AND CLIENT RELOADS
// ============================================================================

static bool run_cmd(char *const argv[]) {
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static char *run_cmd_capture(const char *cmd) {
    FILE *fp = popen(cmd, "r");
    if (!fp) return NULL;
    size_t cap = 4096, len = 0;
    char *buf = malloc(cap);
    if (!buf) { pclose(fp); return NULL; }
    size_t n;
    while ((n = fread(buf + len, 1, cap - len - 1, fp)) > 0) {
        len += n;
        if (len + 1 >= cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) { free(buf); pclose(fp); return NULL; }
            buf = nb;
        }
    }
    buf[len] = '\0';
    pclose(fp);
    return buf;
}

bool query_wallpaper(char out[PATH_MAX]) {
    out[0] = '\0';
    char *json = run_cmd_capture("awww query json 2>/dev/null");
    if (json && json[0]) {
        const char *img = strstr(json, "\"image\"");
        if (img) {
            const char *colon = strchr(img, ':');
            if (colon) {
                const char *q1 = strchr(colon, '"');
                if (q1) {
                    q1++;
                    const char *q2 = strchr(q1, '"');
                    if (q2) {
                        size_t len = (size_t)(q2 - q1);
                        if (len < PATH_MAX) {
                            memcpy(out, q1, len);
                            out[len] = '\0';
                        }
                    }
                }
            }
        }
    }
    free(json);
    if (out[0] && access(out, R_OK) == 0) return true;

    char *txt = run_cmd_capture("awww query 2>/dev/null");
    if (txt) {
        const char *p = strstr(txt, "image: ");
        if (p) {
            p += 7;
            while (*p == ' ') p++;
            const char *nl = strpbrk(p, "\r\n");
            size_t len = nl ? (size_t)(nl - p) : strlen(p);
            if (len < PATH_MAX) {
                memcpy(out, p, len);
                out[len] = '\0';
            }
        }
        free(txt);
    }
    return out[0] && access(out, R_OK) == 0;
}

void sync_sddm_assets(const char *wallpaper, const ThemeRoles *r) {
    if (access(DTHEME_SDDM_DIR, W_OK) != 0) return;

    char wp_dst[DTHEME_BUF_PATH];
    snprintf(wp_dst, sizeof(wp_dst), "%s/wallpaper", DTHEME_SDDM_DIR);
    if (wallpaper && wallpaper[0] && access(wallpaper, R_OK) == 0) {
        copy_file_atomic(wallpaper, wp_dst, 0644);
    }

    char face_src[DTHEME_BUF_PATH], face_dst[DTHEME_BUF_PATH];
    snprintf(face_src, sizeof(face_src), "%s/.face", g_paths.home);
    snprintf(face_dst, sizeof(face_dst), "%s/face", DTHEME_SDDM_DIR);
    if (access(face_src, R_OK) == 0) {
        copy_file_atomic(face_src, face_dst, 0644);
    }

    char font_family[128] = "JetBrainsMono Nerd Font";
    int corner_radius = 0;
    char qs_settings[DTHEME_BUF_PATH];
    snprintf(qs_settings, sizeof(qs_settings), "%s/.config/quickshell/settings.json", g_paths.home);
    char *stxt = read_file_str(qs_settings);
    if (stxt) {
        json_extract_str(stxt, "fontFamily", font_family, sizeof(font_family));
        const char *cr = strstr(stxt, "\"cornerRadius\"");
        if (cr) {
            const char *colon = strchr(cr, ':');
            if (colon) corner_radius = clamp_i(atoi(colon + 1), 0, 24);
        }
        free(stxt);
    }

    char conf_dst[DTHEME_BUF_PATH];
    snprintf(conf_dst, sizeof(conf_dst), "%s/theme.conf", DTHEME_SDDM_DIR);
    char conf_buf[DTHEME_BUF_PATH * 2 + 1024];
    snprintf(conf_buf, sizeof(conf_buf),
        "[General]\n"
        "background=%s\n"
        "avatar=%s\n"
        "fontFamily=%s\n"
        "cornerRadius=%d\n"
        "mode=%s\n"
        "inspiration=%s\n"
        "colorBackground=%s\n"
        "colorForeground=%s\n"
        "colorSurface=%s\n"
        "colorOnSurface=%s\n"
        "colorSurfaceVariant=%s\n"
        "colorOnSurfaceVariant=%s\n"
        "colorPrimary=%s\n"
        "colorOnPrimary=%s\n"
        "colorOutline=%s\n"
        "colorOutlineVariant=%s\n"
        "colorError=%s\n"
        "colorWarning=%s\n"
        "colorSuccess=%s\n",
        wp_dst, face_dst, font_family, corner_radius,
        r->_mode, r->_inspiration,
        r->background, r->on_background,
        r->surface, r->on_surface,
        r->surface_variant, r->on_surface_variant,
        r->primary, r->on_primary,
        r->outline, r->outline_variant,
        r->error, r->warning.color, r->success.color);
    atomic_write(conf_dst, conf_buf);

    char local_dst[DTHEME_BUF_PATH + 64];
    snprintf(local_dst, sizeof(local_dst), "%s/sddm/theme.conf", g_paths.theme_dir);
    atomic_write(local_dst, conf_buf);
}

static void touch_inplace_for_gio(const char *path) {
    char *content = read_file_str(path);
    if (!content) return;
    int fd = open(path, O_WRONLY | O_TRUNC);
    if (fd >= 0) {
        size_t len = strlen(content);
        ssize_t wr = write(fd, content, len);
        (void)wr;
        close(fd);
    }
    free(content);
}

static void reload_ghostty_instances(void) {
    DIR *d = opendir("/proc");
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] < '1' || ent->d_name[0] > '9') continue;
        pid_t pid = (pid_t)atoi(ent->d_name);
        if (pid <= 0) continue;

        char comm_path[128];
        snprintf(comm_path, sizeof(comm_path), "/proc/%d/comm", (int)pid);
        FILE *f = fopen(comm_path, "r");
        if (!f) continue;
        char comm[64] = {0};
        if (fgets(comm, sizeof(comm), f)) {
            if (strncmp(comm, "ghostty", 7) == 0 && (comm[7] == '\n' || comm[7] == '\0')) {
                kill(pid, SIGUSR2);
            }
        }
        fclose(f);
    }
    closedir(d);
}

// Terminate any stale dtheme or legacy update_theme watcher running an older/deleted binary
// and spawn a fresh `dtheme watch` daemon if one was replaced.
static void cleanup_stale_watchers(void) {
    struct stat self_st;
    bool have_self = (stat("/proc/self/exe", &self_st) == 0);
    pid_t my_pid = getpid();
    bool killed_stale_watcher = false;

    DIR *d = opendir("/proc");
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] < '1' || ent->d_name[0] > '9') continue;
        pid_t pid = (pid_t)atoi(ent->d_name);
        if (pid <= 0 || pid == my_pid) continue;

        char comm_path[128];
        snprintf(comm_path, sizeof(comm_path), "/proc/%d/comm", (int)pid);
        FILE *f = fopen(comm_path, "r");
        if (!f) continue;
        char comm[64] = {0};
        bool is_legacy = false, is_dtheme = false;
        if (fgets(comm, sizeof(comm), f)) {
            is_legacy = (strncmp(comm, "update_theme", 12) == 0);
            is_dtheme = (strncmp(comm, "dtheme", 6) == 0 && (comm[6] == '\n' || comm[6] == '\0'));
        }
        fclose(f);
        if (!is_legacy && !is_dtheme) continue;

        if (is_legacy) {
            kill(pid, SIGTERM);
            killed_stale_watcher = true;
            continue;
        }

        char exe_link[128], exe_target[PATH_MAX];
        snprintf(exe_link, sizeof(exe_link), "/proc/%d/exe", (int)pid);
        ssize_t rlen = readlink(exe_link, exe_target, sizeof(exe_target) - 1);
        bool is_deleted = false;
        if (rlen > 0) {
            exe_target[rlen] = '\0';
            if (strstr(exe_target, "(deleted)") != NULL) is_deleted = true;
        }

        struct stat pst;
        bool diff_inode = (have_self && stat(exe_link, &pst) == 0 && pst.st_ino != self_st.st_ino);

        if (is_deleted || diff_inode) {
            kill(pid, SIGTERM);
            killed_stale_watcher = true;
        }
    }
    closedir(d);

    if (killed_stale_watcher && !g_paths.no_notify) {
        pid_t pid = fork();
        if (pid == 0) {
            setsid();
            int devnull = open("/dev/null", O_RDWR);
            if (devnull >= 0) {
                dup2(devnull, STDIN_FILENO);
                dup2(devnull, STDOUT_FILENO);
                dup2(devnull, STDERR_FILENO);
                close(devnull);
            }
            char bin_path[DTHEME_BUF_PATH];
            snprintf(bin_path, sizeof(bin_path), "%s/.local/bin/dtheme", g_paths.home);
            execl(bin_path, bin_path, "watch", (char *)NULL);
            _exit(0);
        }
    }
}

void notify_clients(void) {
    if (g_paths.no_notify) return;

    char colors_css[DTHEME_BUF_PATH], style_path[DTHEME_BUF_PATH];
    snprintf(colors_css, sizeof(colors_css), "%s/.config/waybar/colors.css", g_paths.home);
    snprintf(style_path, sizeof(style_path), "%s/.config/waybar/style.css", g_paths.home);
    touch_inplace_for_gio(colors_css);
    touch_inplace_for_gio(style_path);

    reload_ghostty_instances();

    char *args_qs[] = {"quickshell", "ipc", "call", "theme", "reload", NULL};
    run_cmd(args_qs);

    char *args_hypr[] = {"hyprctl", "reload", NULL};
    run_cmd(args_hypr);

    char *args_spoti[] = {"spotifast", "reload-themes", NULL};
    run_cmd(args_spoti);

    char *args_vic[] = {"vicinae", "theme", "set", "dtheme", NULL};
    run_cmd(args_vic);
}

// Flip GTK / libadwaita / portal appearance LAST so GTK apps always read up-to-date CSS.
void set_desktop_preference(const char *mode) {
    if (g_paths.no_notify) return;

    bool is_dark = (strcmp(mode, "dark") == 0);
    const char *cs    = is_dark ? "prefer-dark" : "prefer-light";
    const char *gtk_t = is_dark ? "Adwaita-dark" : "Adwaita";

    char *args_gtk[] = {"gsettings", "set", "org.gnome.desktop.interface",
                        "gtk-theme", (char *)gtk_t, NULL};
    run_cmd(args_gtk);

    char *args_cs[] = {"gsettings", "set", "org.gnome.desktop.interface",
                       "color-scheme", (char *)cs, NULL};
    run_cmd(args_cs);
}

// ============================================================================
// 4. APPLY PIPELINE & DAEMON WATCHER
// ============================================================================

static bool generate_theme(const char *wallpaper, const char *mode,
                           const DthemeConfig *cfg, const InspirationPreset *preset) {
    snprintf(g_paths.current_wallpaper, sizeof(g_paths.current_wallpaper),
             "%s", wallpaper ? wallpaper : "");

    char key[64];
    compute_cache_key(wallpaper, mode, cfg, preset, key);
    if (!key[0]) return false;

    ThemeRoles roles;
    bool from_cache = load_cached_roles(key, &roles);
    if (!from_cache) {
        build_roles(wallpaper, mode, cfg, preset, &roles);
        snprintf(roles._cache_key, sizeof(roles._cache_key), "%s", key);
        save_cached_roles(&roles);
    }

    char scheme_path[DTHEME_BUF_PATH + 128];
    if (!write_dtheme_scheme(&roles, scheme_path)) {
        return false;
    }

    if (!render_configured_templates(&roles)) {
        fprintf(stderr, "[dtheme] Failed to render templates from %s\n", g_paths.config_file);
        return false;
    }

    sync_sddm_assets(wallpaper, &roles);

    printf("[dtheme] %s (%s) accent %s, bg %s%s\n",
           preset->name, mode, roles.primary, roles.background,
           from_cache ? " (cached)" : "");
    return true;
}

bool apply_theme(const char *wallpaper, const char *mode,
                 const DthemeConfig *cfg, bool force) {
    InspirationPreset preset;
    if (!resolve_preset(cfg->inspiration, &preset)) {
        fprintf(stderr, "[dtheme] Preset '%s' not found; falling back to vercel-black.\n", cfg->inspiration);
        resolve_preset("vercel-black", &preset);
    }

    if (!force && wallpaper && wallpaper[0] && access(g_paths.config_file, R_OK) == 0) {
        char key[64] = {0};
        compute_cache_key(wallpaper, mode, cfg, &preset, key);
        ThemeRoles cached;
        if (key[0] && load_cached_roles(key, &cached)) {
            set_desktop_preference(mode);
            return true;
        }
    }

    if (!wallpaper || !wallpaper[0]) {
        printf("[dtheme] %s mode saved (%s). No active awww image; wallpaper adaptation will apply when one appears.\n",
               mode, preset.name);
        set_desktop_preference(mode);
        return true;
    }

    if (access(wallpaper, R_OK) != 0) {
        fprintf(stderr, "[dtheme] Wallpaper not found: %s\n", wallpaper);
        set_desktop_preference(mode);
        return false;
    }

    bool ok = generate_theme(wallpaper, mode, cfg, &preset); // 1. files on disk
    if (ok) {
        notify_clients();                                     // 2. other clients
    }
    set_desktop_preference(mode);                             // 3. GTK trigger, LAST
    return ok;
}

static int acquire_lock(const char *path, bool blocking) {
    mkdir_parent(path);
    int fd = open(path, O_CREAT | O_RDWR, 0644);
    if (fd < 0) return -1;
    int flags = LOCK_EX | (blocking ? 0 : LOCK_NB);
    if (flock(fd, flags) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

bool apply_current(const char *explicit_wp, const char *preset_override, bool force) {
    cleanup_stale_watchers();
    int lock_fd = acquire_lock(g_paths.apply_lock, true);

    DthemeConfig cfg;
    load_config(&cfg);
    if (preset_override && preset_override[0]) {
        snprintf(cfg.inspiration, sizeof(cfg.inspiration), "%s", preset_override);
    }

    char mode[16];
    read_mode(mode);

    char wp[PATH_MAX] = {0};
    if (explicit_wp && explicit_wp[0]) {
        if (!realpath(explicit_wp, wp)) snprintf(wp, sizeof(wp), "%s", explicit_wp);
    } else {
        query_wallpaper(wp);
    }

    bool ok = apply_theme(wp[0] ? wp : NULL, mode, &cfg, force);
    if (lock_fd >= 0) close(lock_fd);
    return ok;
}

int select_mode(const char *cmd, const char *preset_override) {
    cleanup_stale_watchers();
    int lock_fd = acquire_lock(g_paths.apply_lock, true);

    DthemeConfig cfg;
    load_config(&cfg);
    if (preset_override && preset_override[0]) {
        snprintf(cfg.inspiration, sizeof(cfg.inspiration), "%s", preset_override);
    }

    char current[16], mode[16];
    read_mode(current);

    if (strcmp(cmd, "toggle") == 0) {
        strcpy(mode, strcmp(current, "light") == 0 ? "dark" : "light");
    } else {
        snprintf(mode, sizeof(mode), "%s", cmd);
    }

    save_mode(mode);
    printf("[dtheme] Saved appearance: %s\n", mode);

    char wp[PATH_MAX] = {0};
    query_wallpaper(wp);
    bool ok = apply_theme(wp[0] ? wp : NULL, mode, &cfg, true);
    if (lock_fd >= 0) close(lock_fd);
    return ok ? 0 : 1;
}

int watch_loop(const char *preset_override) {
    cleanup_stale_watchers();
    int wlock = acquire_lock(g_paths.watch_lock, false);
    if (wlock < 0) {
        printf("[dtheme] A watcher daemon is already running.\n");
        return 0;
    }

    printf("[dtheme] Watching wallpaper, mode, and config (%s).\n", g_paths.config_file);
    fflush(stdout);

    struct stat self_st;
    bool have_self = (stat("/proc/self/exe", &self_st) == 0);
    char bin_path[DTHEME_BUF_PATH];
    snprintf(bin_path, sizeof(bin_path), "%s/.local/bin/dtheme", g_paths.home);

    char prev_sig[DTHEME_BUF_PATH] = {0};
    while (1) {
        struct stat disk_st;
        if (have_self && stat(bin_path, &disk_st) == 0 && disk_st.st_ino != self_st.st_ino) {
            close(wlock);
            execl(bin_path, bin_path, "watch", (char *)NULL);
        }

        char wp[PATH_MAX] = {0};
        bool has_wp = query_wallpaper(wp);
        bool ok = true;
        char sig[DTHEME_BUF_PATH] = {0};

        int alock = acquire_lock(g_paths.apply_lock, true);

        DthemeConfig cfg;
        load_config(&cfg);
        if (preset_override && preset_override[0]) {
            snprintf(cfg.inspiration, sizeof(cfg.inspiration), "%s", preset_override);
        }
        InspirationPreset preset;
        if (!resolve_preset(cfg.inspiration, &preset)) {
            resolve_preset("vercel-black", &preset);
        }

        char mode[16];
        read_mode(mode);

        if (!has_wp) {
            snprintf(sig, sizeof(sig), "NONE|%s|%s", mode, preset.name);
        } else {
            compute_cache_key(wp, mode, &cfg, &preset, sig);
        }

        if (sig[0] && strcmp(sig, prev_sig) != 0) {
            // Force re-render when signature changes (e.g., config.toml or preset edited)
            ok = apply_theme(has_wp ? wp : NULL, mode, &cfg, prev_sig[0] != '\0');
            snprintf(prev_sig, sizeof(prev_sig), "%s", sig);
        }
        if (alock >= 0) close(alock);

        if (!ok) sleep(5);
        usleep(1000000); // 1.0s poll
    }
    close(wlock);
    return 0;
}

int cmd_sync_sddm(const char *explicit_wp, const char *preset_override) {
    DthemeConfig cfg;
    load_config(&cfg);
    if (preset_override && preset_override[0]) {
        snprintf(cfg.inspiration, sizeof(cfg.inspiration), "%s", preset_override);
    }
    InspirationPreset preset;
    if (!resolve_preset(cfg.inspiration, &preset)) {
        resolve_preset("vercel-black", &preset);
    }

    char mode[16];
    read_mode(mode);
    char wp[PATH_MAX] = {0};
    if (explicit_wp && explicit_wp[0]) {
        if (!realpath(explicit_wp, wp)) snprintf(wp, sizeof(wp), "%s", explicit_wp);
    } else {
        query_wallpaper(wp);
    }
    if (!wp[0] || access(wp, R_OK) != 0) {
        fprintf(stderr, "[dtheme] No readable active wallpaper found for SDDM sync.\n");
        return 1;
    }

    char key[64];
    compute_cache_key(wp, mode, &cfg, &preset, key);
    ThemeRoles roles;
    if (!key[0] || !load_cached_roles(key, &roles)) {
        build_roles(wp, mode, &cfg, &preset, &roles);
    }
    if (access(DTHEME_SDDM_DIR, W_OK) != 0) {
        fprintf(stderr, "[dtheme] %s is not writable (SDDM sync directory not initialized yet).\n", DTHEME_SDDM_DIR);
        return 1;
    }
    sync_sddm_assets(wp, &roles);
    printf("[dtheme] Synced SDDM assets (%s/%s, %s) -> %s\n",
           preset.name, mode, roles.primary, DTHEME_SDDM_DIR);
    return 0;
}
